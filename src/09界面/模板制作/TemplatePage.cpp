// 20261011 ZJH Q2c-T9：模板制作页。三栏怎么摆、谁做决策见 TemplatePage.h
#include "TemplatePage.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气

#include "CavityPage.h"     // 20261111 ZJH S2：穴位部件（右栏的「穴位」区）
#include "CavitySession.h"  // 20261111 ZJH S2：穴位会话（控制器持有；部件的信号转给它）
#include "ElidedChip.h"     // 「图：…」标签（会让路，不撑宽中栏）
#include "IconNames.h"      // 20261028 ZJH P3-b：「高级」开合箭头的图标名
#include "Icons.h"          // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"  // 20261028 ZJH P3-g：空状态
#include "WheelGuard.h"     // 20261112 ZJH 走查修复二项 3：右栏数值框 / 下拉没焦点不吃滚轮
#include "UiMetrics.h"      // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌
#include "HalconView.h"     // 图上编辑（模型框手柄、拖框、点击、半透明区域、标记）
#include "PreviewStrip.h"   // 自己的一份预览条
#include "RecordView.h"     // 评估那一轮的显示数据
#include "DisplayPack.h"    // 20261026 ZJH P2-t2：没找到时往显示包里补参考轮廓
#include "TemplateAccess.h"      // 20261112 ZJH 现象 C：untrainedEnableWhy（没训练过的份启用勾灰掉时的悬停说明）
#include "TemplateEffectBar.h"   // 20261026 ZJH P2-t2：图下沿效果条
#include "TemplateExtras.h"       // 20261111 ZJH S3：「更多」会话（体检、金字塔层、模板包、标准形状、自动建议）
#include "TemplateErase.h"       // 20261026 ZJH P2-t5：擦边的点中半径
#include "TemplateList.h"        // 20261104 ZJH P3b：keyTemplates（右栏管着的模板表键）

#include <QButtonGroup>
#include <QCheckBox>
#include <QCoreApplication>   // 20261104 ZJH P5-6 匿名空间里的撤销步名走 translate
#include <QPainter>      // 20261104 ZJH P5-6 掩模颜色按钮上的色块
#include <QComboBox>
#include <QDateTime>
#include <QDialog>          // 20261111 ZJH S3：标准形状取参数的小对话框
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFileInfo>     // 20261011 ZJH Q2c 评审 F23：「保存在」取目录
#include <QFrame>        // 20261104 ZJH P3b：「画模板」卡
#include <QGridLayout>   // 20261026 ZJH P2-t1：建模参数一行三格（20261104 ZJH P3b：键值、查找期、建模、高级同一张）
#include <QHBoxLayout>
#include <QMetaMethod>   // 20261106 ZJH 现场简化 P3：看 positionPicked 有没有接宿主
#include <QHeaderView>
#include <QHideEvent>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>       // 20261111 ZJH S3：多模板那一份的名字框
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>   // 20261104 ZJH P5-6 右栏被横着滚走过时拉回最左
#include <QStyle>       // 20261104 ZJH P5-6 竖滚动条的宽
#include <QShortcut>   // 20261021 ZJH Q16b-P3：取样时 Esc 退出
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QTimer>      // 20261011 ZJH Q2c 评审 F2 / F22：推迟重建、删除确认的 3 秒
#include <algorithm>   // std::min
#include <cmath>       // std::abs
#include <utility>     // std::pair（工具按钮与编号）

namespace quartz::ui {

namespace {
// 20261011 ZJH 一行键值（右栏「用在 / 掩模 / 原点」）
QLabel* valueLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);  // 20261031 ZJH 新建标签，字是传进来的值
    p->setWordWrap(true);   // 20261011 ZJH 长路径折行，不撑宽右栏（全屏窗口被撑出屏幕的老坑）
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 字可以用鼠标选中复制
    return p;               // 20261031 ZJH 交回建好的标签
}
// 20261011 ZJH 小节标题
QLabel* sectionLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);  // 20261031 ZJH 新建标签
    QFont f = p->font();                     // 20261031 ZJH 在标签现有字体上改，只动粗细
    f.setBold(true);  // 20261031 ZJH 小节标题用粗体，和下面的键值行分开
    p->setFont(f);    // 20261031 ZJH 粗体字体设回标签才生效
    return p;         // 20261031 ZJH 交回建好的标题
}
// 20261104 ZJH P5-6 掩模颜色按钮上的小色块（关注 = 只画边、不填）
QIcon maskSwatch(const QColor& color, bool bFill, qreal dDpr) {
    const int nSide = 14;                                     // 20261104 ZJH 色块边长（逻辑像素）
    QPixmap pm(QSize(nSide, nSide) * dDpr);                   // 20261104 ZJH 按屏幕缩放出物理像素（150 % 不糊）
    pm.setDevicePixelRatio(dDpr);
    pm.fill(Qt::transparent);                                 // 20261104 ZJH 底透明
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QColor(128, 128, 128));                          // 20261104 ZJH 中灰描边（两套主题都看得见）
    p.setBrush(bFill ? QBrush(color) : QBrush(Qt::NoBrush));  // 20261104 ZJH 不关注 / 不关注但计分填色，关注只画框
    p.drawRect(0, 0, nSide - 1, nSide - 1);
    return QIcon(pm);
}

// 20261104 ZJH P5-6 涂掩模时把模型框画成一圈（框外的掩模不起作用，涂的时候要看得见模型在哪）；点是 (列, 行)，见 Overlay.h
// 20261106 ZJH 现场简化 P1b：图上别处也能匹配的那几个实例——每个一圈红圈（半径取模型框的半个长边，取不到按 40 px）加一行分数
QVector<abi::OverlayItem> otherMatchMarks(const QVector<EvalOutcome::Instance>& vecOthers, const QVariantMap& roi, const QString& strNode) {
    double dRadius = 40.0;   // 20261106 ZJH 缺省半径
    const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };
    if (roi.contains(QStringLiteral("r1"))) dRadius = 0.5 * std::max(std::abs(v("r2") - v("r1")), std::abs(v("c2") - v("c1")));   // 20261106 ZJH 轴对齐框
    else if (roi.contains(QStringLiteral("len1"))) dRadius = std::max(v("len1"), v("len2"));                                       // 20261106 ZJH 旋转框
    else if (roi.contains(QStringLiteral("radius"))) dRadius = v("radius");                                                        // 20261106 ZJH 圆
    if (!(dRadius > 1.0)) dRadius = 40.0;   // 20261106 ZJH 框退化：按缺省
    QVector<abi::OverlayItem> vec;           // 20261106 ZJH 交回的图元
    for (const EvalOutcome::Instance& in : vecOthers) {
        abi::OverlayItem circ;               // 20261106 ZJH 红圈
        circ.strNode = strNode;
        circ.kind = abi::OverlayKind::Circle;
        circ.color = abi::OverlayColor::Ng;
        circ.dRow = in.dRow;
        circ.dCol = in.dCol;
        circ.dRadius = dRadius;
        vec.push_back(circ);
        abi::OverlayItem txt;                // 20261106 ZJH 圈上方写分数
        txt.strNode = strNode;
        txt.kind = abi::OverlayKind::Text;
        txt.color = abi::OverlayColor::Ng;
        txt.pts = {QPointF(in.dCol - dRadius, in.dRow - dRadius)};
        txt.strText = QCoreApplication::translate("quartz::ui::TemplatePage", "这里也能匹配 %1").arg(in.dScore, 0, 'f', 2);
        vec.push_back(txt);
    }
    return vec;   // 20261106 ZJH 交回
}

// 20261111 ZJH 用户 11-11「匹配工具只有判定搜索个数没有设置搜索个数」：节点要找多个时，过门限的每个实例写一行正常色（OK 色）的「找到 #序号 分数」。
// 与 otherMatchMarks（只找 1 个时「别处也能匹配」的红色警告）语义相反：这几处就是要的结果。
// 20261111 ZJH 用户 11-11 看图后「外面这个圆是怎么来的」→「去掉」：原先每个实例还套一个模型框大小的圆，实例挨得近时圈互相压、和模型轮廓叠着也多余——只留文字。
// 文字仍放在实例的左上（偏移 = 模型框的半个长边，取不到按 40 px），不压在模型轮廓上
QVector<abi::OverlayItem> foundMatchMarks(const QVector<EvalOutcome::Instance>& vecFound, const QVariantMap& roi, const QString& strNode) {
    double dRadius = 40.0;   // 20261111 ZJH 文字离实例中心的缺省偏移
    const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };   // 20261111 ZJH 取模型框的一个数
    if (roi.contains(QStringLiteral("r1"))) dRadius = 0.5 * std::max(std::abs(v("r2") - v("r1")), std::abs(v("c2") - v("c1")));   // 20261111 ZJH 轴对齐框
    else if (roi.contains(QStringLiteral("len1"))) dRadius = std::max(v("len1"), v("len2"));                                       // 20261111 ZJH 旋转框
    else if (roi.contains(QStringLiteral("radius"))) dRadius = v("radius");                                                        // 20261111 ZJH 圆
    if (!(dRadius > 1.0)) dRadius = 40.0;   // 20261111 ZJH 框退化：按缺省
    QVector<abi::OverlayItem> vec;           // 20261111 ZJH 交回的图元
    for (qsizetype i = 0; i < vecFound.size(); ++i) {   // 20261111 ZJH 逐个找到的实例（已按分数从高到低）
        const EvalOutcome::Instance& in = vecFound.at(i);   // 20261111 ZJH 这一个
        abi::OverlayItem txt;                // 20261111 ZJH 实例左上方写序号与分数（不再套圆）
        txt.strNode = strNode;               // 20261111 ZJH 预览条按节点过滤图元
        txt.kind = abi::OverlayKind::Text;
        txt.color = abi::OverlayColor::Ok;   // 20261111 ZJH 正常色：这是要的结果
        txt.pts = {QPointF(in.dCol - dRadius, in.dRow - dRadius)};   // 20261111 ZJH 锚点：模型框的左上（列 = x、行 = y）
        txt.strText = QCoreApplication::translate("quartz::ui::TemplatePage", "找到 #%1 %2").arg(i + 1).arg(in.dScore, 0, 'f', 2);
        vec.push_back(txt);
    }
    return vec;   // 20261111 ZJH 交回
}

QVector<abi::OverlayItem> modelBoxOutline(const QVariantMap& roi, const QString& strNode) {
    QVector<QPointF> pts;   // 20261104 ZJH 四个角，回到起点闭合
    const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };
    if (roi.contains(QStringLiteral("r1"))) {            // 20261104 ZJH 轴对齐矩形
        pts = {{v("c1"), v("r1")}, {v("c2"), v("r1")}, {v("c2"), v("r2")}, {v("c1"), v("r2")}, {v("c1"), v("r1")}};
    } else if (roi.contains(QStringLiteral("len1"))) {   // 20261104 ZJH 旋转矩形：长轴方向 (cos φ, −sin φ)（行朝下、角度逆时针），短轴与它垂直
        const double dPhi = v("phi"), dL1 = v("len1"), dL2 = v("len2"), dR = v("row"), dC = v("col");
        const QPointF u(std::cos(dPhi) * dL1, -std::sin(dPhi) * dL1);   // 20261104 ZJH 半长轴（列, 行）
        const QPointF w(std::sin(dPhi) * dL2, std::cos(dPhi) * dL2);    // 20261104 ZJH 半短轴（列, 行）
        const QPointF c(dC, dR);
        pts = {c - u - w, c + u - w, c + u + w, c - u + w, c - u - w};
    } else {
        return {};                                       // 20261104 ZJH 别的形状不画
    }
    abi::OverlayItem it;
    it.strNode = strNode;                    // 20261104 ZJH 预览条按节点过滤图元
    it.kind = abi::OverlayKind::Polyline;    // 20261104 ZJH 闭合折线
    it.color = abi::OverlayColor::Info;      // 20261104 ZJH 信息色（不抢掩模的红 / 黄）
    it.pts = pts;
    return {it};
}

// 20261112 ZJH 走查修复二项 3：右栏里的数值框 / 下拉装滚轮守卫（installWheelGuard 在 WheelGuard.h：右栏是滚动区，滚到它们上面一格就改值并立刻生效、记审计，走查时最低分数被滚成 0.10）

// 20261111 ZJH S3：「标准形状…」取参数的小对话框——形状种类、外接尺寸、（圆环 / 十字才有的）一个比例、极性。逐项照 NodeSetupWindow::onStandardShape 里那个就地拼的小框搬来
// （就四个控件、只被这一处用，不另拆文件）。点确定交回真并把选的填进 *pSpec；取消交回假
bool askStandardShape(QWidget* pParent, StandardShapeSpec* pSpec) {
    QDialog dlg(pParent);   // 20261111 ZJH 对话框（模态：算一层对话框，用户规矩「一个功能最多两级窗口」）
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::TemplatePage", "用标准形状建模"));
    auto* pForm = new QFormLayout(&dlg);   // 20261111 ZJH 表单式排版，一行一个输入
    auto* pKind = new QComboBox(&dlg);     // 20261111 ZJH 形状下拉
    for (const QString& strKind : standardShapeKinds()) pKind->addItem(standardShapeLabel(strKind), strKind);   // 20261111 ZJH 显示中文名、存形状代号
    auto* pSize = new QDoubleSpinBox(&dlg);   // 20261111 ZJH 尺寸输入
    pSize->setRange(8.0, 4000.0);             // 20261111 ZJH 尺寸范围，单位像素
    pSize->setDecimals(0);                    // 20261111 ZJH 只要整数
    pSize->setValue(120.0);                   // 20261111 ZJH 缺省 120 像素
    pSize->setSuffix(QStringLiteral(" px"));   // 20261111 ZJH 单位后缀
    auto* pRatio = new QDoubleSpinBox(&dlg);  // 20261111 ZJH 比例输入，圆环和十字才用
    pRatio->setRange(0.05, 0.95);   // 20261111 ZJH 比例范围
    pRatio->setDecimals(2);   // 20261111 ZJH 两位小数
    pRatio->setSingleStep(0.05);   // 20261111 ZJH 步长
    pRatio->setValue(0.50);                   // 20261111 ZJH 缺省一半
    auto* pLabRatio = new QLabel(QCoreApplication::translate("quartz::ui::TemplatePage", "内径比例"), &dlg);   // 20261111 ZJH 比例那一行的标签，随形状改字
    auto* pPolarity = new QComboBox(&dlg);    // 20261111 ZJH 极性下拉
    pPolarity->addItem(QCoreApplication::translate("quartz::ui::TemplatePage", "亮图形 / 暗底"), true);   // 20261111 ZJH 亮图形暗底（数据 true）
    pPolarity->addItem(QCoreApplication::translate("quartz::ui::TemplatePage", "暗图形 / 亮底"), false);   // 20261111 ZJH 暗图形亮底（数据 false）
    pForm->addRow(QCoreApplication::translate("quartz::ui::TemplatePage", "形状"), pKind);   // 20261111 ZJH 形状一行
    pForm->addRow(QCoreApplication::translate("quartz::ui::TemplatePage", "尺寸（外接）"), pSize);   // 20261111 ZJH 尺寸一行
    pForm->addRow(pLabRatio, pRatio);   // 20261111 ZJH 比例一行（标签随形状改字）
    pForm->addRow(QCoreApplication::translate("quartz::ui::TemplatePage", "极性"), pPolarity);   // 20261111 ZJH 极性一行
    auto* pBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);   // 20261111 ZJH 确定与取消
    // 20261112 ZJH 走查修复二项 4b：进程没装 Qt 译文，标准按钮不改字就是英文 OK / Cancel（同工具工作区路径框、判定总表对话框的做法）
    pBox->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::TemplatePage", "确定"));       // 20261112 ZJH 确定键文字
    pBox->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::TemplatePage", "取消"));   // 20261112 ZJH 取消键文字
    pForm->addRow(pBox);   // 20261111 ZJH 确定 / 取消一行
    QObject::connect(pBox, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);   // 20261111 ZJH 点确定：对话框接受
    QObject::connect(pBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);   // 20261111 ZJH 点取消：对话框拒绝
    // 20261111 ZJH 比例只有圆环与十字用得上：圆与方选中时整行藏掉（摆一个当前形状根本不参与的输入框，用户会以为自己漏填了什么）
    const auto fnSyncRatio = [pKind, pRatio, pLabRatio] {
        const QString strKind = pKind->currentData().toString();   // 20261111 ZJH 当前形状代号
        const bool bRing = strKind == QLatin1String("ring");   // 20261111 ZJH 是圆环
        const bool bCross = strKind == QLatin1String("cross");   // 20261111 ZJH 是十字
        pLabRatio->setVisible(bRing || bCross);   // 20261111 ZJH 比例标签只有圆环 / 十字才露
        pRatio->setVisible(bRing || bCross);   // 20261111 ZJH 比例输入只有圆环 / 十字才露
        pLabRatio->setText(bCross ? QCoreApplication::translate("quartz::ui::TemplatePage", "臂宽比例") : QCoreApplication::translate("quartz::ui::TemplatePage", "内径比例"));   // 20261111 ZJH 十字叫臂宽比例，圆环叫内径比例
        if (bCross && pRatio->value() > 0.5) pRatio->setValue(0.25);   // 20261111 ZJH 十字的臂宽比例超过一半压回 0.25
    };
    QObject::connect(pKind, &QComboBox::currentIndexChanged, &dlg, [fnSyncRatio] { fnSyncRatio(); });   // 20261111 ZJH 换形状：比例那一行跟着露 / 藏
    fnSyncRatio();   // 20261111 ZJH 先按缺省形状同步一次
    if (dlg.exec() != QDialog::Accepted) return false;   // 20261111 ZJH 用户取消
    pSpec->strKind = pKind->currentData().toString();    // 20261111 ZJH 形状代号
    pSpec->dSize = pSize->value();                       // 20261111 ZJH 外接尺寸
    pSpec->bLightOnDark = pPolarity->currentData().toBool();   // 20261111 ZJH 极性
    if (pSpec->strKind == QLatin1String("ring")) pSpec->dInnerRatio = pRatio->value();   // 20261111 ZJH 圆环带内径比例
    if (pSpec->strKind == QLatin1String("cross")) pSpec->dArmRatio = pRatio->value();    // 20261111 ZJH 十字带臂宽比例
    return true;   // 20261111 ZJH 用户点了确定，*pSpec 已填好
}
}   // namespace

// 20261031 ZJH 构造：先建三栏，再设调机态的两条开关，最后连上控制器的信号
TemplatePage::TemplatePage(TemplatePageController* pCtl, QWidget* pParent) : QWidget(pParent), m_pCtl(pCtl) {
    buildUi();                     // 20261031 ZJH 建三栏控件与页内接线
    if (!m_pCtl) return;           // 20261031 ZJH 没有控制器：只摆空界面
    m_pCtl->setGateWorse(false);   // 20261026 ZJH P2-t3（D-p）：调机态变差也照用、标红；生产态（setProductionMode）把门关回来
    m_pCtl->setLiveRetrain(true);  // 20261026 ZJH P2-t4（D-p）：调机态建模参数改了马上重训
    // 20261031 ZJH 控制器说有变化：中栏当场跟上，清单与右栏推到下一轮
    connect(m_pCtl, &TemplatePageController::changed, this, [this] {
        // 20261106 ZJH 现场简化 P6（AlignSim 实测：换了一个模板，底下还写着上一个的回测结果）：提示行是上一条的就清掉
        const QString strKeyNow = m_pCtl->current() ? m_pCtl->current()->key() : QString();
        if (strKeyNow != m_strHintKey) {
            m_pHint->clear();
            m_strHintKey = strKeyNow;
        }
        syncCenter();        // 20261011 ZJH 按钮与状态行：只改属性、不删控件，当场跟上
        syncEmbedRow();      // 20261103 ZJH U4：页顶那一行（选中换了、增删了模板）
        // 20261105 ZJH P6 评审 2：几何定位要改的框换了（右栏改了 Blob 的 shape、撤销换回别的形状）——手柄挂到新的框上
        // （排到下一拍：这个信号可能正是右栏某个编辑器发的）
        const TemplateEntry* pChangedE = m_pCtl->current();
        // 20261110 ZJH Mark 工具链走查：跟基准的框——评估带回新基准（换代号变了）也要重挂，手柄才落在工具真正找的地方
        // 20261110 ZJH 模板类同理：模型框跟着找到的位置挪了（换代号变了）也重挂
        if (pChangedE && m_strRoiKey == pChangedE->key()
            && ((pChangedE->eKind == TrainKind::Locator && m_strRoiHung != m_pCtl->locatorRoi()) || m_nRoiHungBase != m_pCtl->locatorBaseSerial())) {
            m_strRoiKey.clear();
            QTimer::singleShot(0, this, [this] { applyTool(); });
        }
        // 20261110 ZJH 用户 11-10「测试时不要显示自己绘制的 ROI」：进 / 出测试显示——手柄跟着收起 / 挂回、图按有没有框重画
        if (m_bTestViewShown != m_pCtl->testView()) {
            m_bTestViewShown = m_pCtl->testView();
            m_strRoiKey.clear();   // 出来时按选中重挂
            QTimer::singleShot(0, this, [this] {
                applyTool();
                showImage();   // 图按有没有框重画
            });
        }
        scheduleRefresh();   // 20261011 ZJH Q2c 评审 F2：清单与右栏推到下一轮——这个信号可能正是右栏某个编辑器发的
    });
    // 20261011 ZJH Q2c 评审 F1：换了方案——收掉图上编辑（掩模会话、手柄），旧图随后由 imageReady 清掉
    connect(m_pCtl, &TemplatePageController::solutionReset, this, [this] {
        endRoiUi();  // 20261031 ZJH 收起模型框手柄
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        disarmRemove();      // 20261031 ZJH 「删除模板」撤掉待确认
    });
    connect(m_pCtl, &TemplatePageController::imageReady, this, &TemplatePage::showImage);  // 20261031 ZJH 图或评估结果变了：重画
    // 20261021 ZJH Q16b 评审 A-9：图换了 / 被清了而取样已不成立（没图、忙）：当场收掉取样、把手柄挂回去（不等下一次悬停才发现）
    connect(m_pCtl, &TemplatePageController::imageReady, this, [this] {
        if (m_bTouch && !touchable()) {  // 20261031 ZJH 取样开着但已不成立
            endTouch();                  // 20261031 ZJH 收掉取样
            applyTool();                 // 20261031 ZJH 手柄按当前工具挂回去
        }
    });
    // 20261031 ZJH 回测进度：有总数才露进度条，状态行跟上
    connect(m_pCtl, &TemplatePageController::progress, this, [this](int nDone, int nTotal) {
        m_pProgress->setVisible(nTotal > 0);  // 20261031 ZJH 有总数才露
        m_pProgress->setRange(0, std::max(1, nTotal));  // 20261031 ZJH 上限至少为 1（上下限都为 0 会变成忙碌样式）
        m_pProgress->setValue(nDone);                   // 20261031 ZJH 已完成张数
        m_pStatus->setText(m_pCtl->statusText());       // 20261031 ZJH 状态行跟上
    });
    // 20261031 ZJH 控制器的提示：写进提示行，并转给宿主的底栏
    connect(m_pCtl, &TemplatePageController::message, this, [this](const QString& strText, int nLevel) {
        m_pHint->setText(strText);               // 20261031 ZJH 写进提示行
        m_pHint->setProperty("level", nLevel);   // 20261011 ZJH 主题按级别上色（0 普通、1 成功、2 警告、3 错误）
        m_strHintKey = m_pCtl->current() ? m_pCtl->current()->key() : QString();   // 20261106 ZJH 现场简化 P6：这句是哪一条的
        emit pageMessage(strText, nLevel);       // 20261031 ZJH 转给宿主（底栏）
    });
    // 20261011 ZJH 训练 / 撤回结束：草稿或线上模型框变了，手柄重挂
    connect(m_pCtl, &TemplatePageController::trainFinished, this, [this](bool bOk) {
        m_strRoiKey.clear();  // 20261031 ZJH 手柄要重挂
        applyTool();          // 20261031 ZJH 按当前工具重挂
        // 20261106 ZJH 现场简化 P3：训好了、同一装配工位还有没训好的位置——接着换到下一个（不用回去再选）
        if (!bOk || !m_bPosNav) return;   // 20261106 ZJH 没训成 / 六步页卡片打开的（卡片自己导航）：不跳
        const QString strNext = m_pCtl->nextUntrainedInGroup();
        if (strNext.isEmpty()) return;   // 20261106 ZJH 都训好了：留在这一条
        pickPosition(strNext);
    });
    // 20261031 ZJH 撤回结束：同样重挂手柄
    connect(m_pCtl, &TemplatePageController::revertFinished, this, [this](bool) {
        if (m_bPainting) armMaskPaint();   // 20261104 ZJH P5-6 评审 2：撤回换了两层，最近一笔的手柄 / 选区作废，按画法重装
        m_strRoiKey.clear();  // 20261031 ZJH 手柄要重挂
        applyTool();          // 20261031 ZJH 按当前工具重挂
    });
    // 20261112 ZJH 走查修复二项 4c：撤 / 重做把方案换回去之前先清提示行（撤销「标准形状训练 v3」后不再写「已生效 v3」，撤销「启用」后不再写「已启用」）
    connect(m_pCtl, &TemplatePageController::undoRestoring, this, [this] {
        m_pHint->clear();                  // 20261112 ZJH 清掉旧话
        m_pHint->setProperty("level", 0);  // 20261112 ZJH 颜色档回普通
    });
    // 20261112 ZJH 走查修复二评审建议 6：撤销 / 重做之后按**当前状态**重写提示行——撤销栈是整个方案会话共享的，撤一步与模板无关的操作也会走到这里，
    // 若只清，取样 / 看金字塔层这类模式还开着、操作说明却没了。模式还开着就写该模式的说明；还原过程中已经发出新提示（提示行非空）就不覆盖
    const auto fnRewriteModeHint = [this] {
        if (!m_pHint->text().isEmpty()) return;   // 20261112 ZJH 已有新提示：不覆盖
        if (m_bTouch) m_pHint->setText(tr("把鼠标停在件上看模型框建议（浅蓝；红 = 不理想），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点「取样」退出"));   // 20261112 ZJH 取样还开着：说怎么用
        else if (m_nLevelView > 0) m_pHint->setText(tr("正在看金字塔层次（只读）：拉回「全部」继续画模板"));   // 20261112 ZJH 还在看金字塔层：说怎么回去
    };
    connect(m_pCtl, &TemplatePageController::restoredByUndo, this, [this, fnRewriteModeHint] {   // 20261025 ZJH P2-b4b 评审 2：撤 / 重做换回了模型框：手柄重挂（不然再碰一下把旧框放进草稿）
        if (m_bPainting) armMaskPaint();   // 20261104 ZJH P5-6 评审 2：同撤回
        m_strRoiKey.clear();  // 20261031 ZJH 手柄要重挂
        applyTool();          // 20261031 ZJH 按当前工具重挂
        fnRewriteModeHint();  // 20261112 ZJH 评审建议 6：按当前模式重写提示行
    });
    // 20261025 ZJH P2-b4b2 评审 1：撤 / 重做换回了某条草稿——手柄重挂、掩模 / 负区域叠加与原点标记重画（同条目时没有新图来触发 showImage）
    connect(m_pCtl, &TemplatePageController::draftRestoredByUndo, this, &TemplatePage::reapplyToolAfterUndo);
    // 20261112 ZJH 评审建议 6：只撤草稿那条路（方案没动、不发 undoRestoring）：模式还开着而提示行空了（撤的步骤里清过）就补回模式说明；不清别的话（线上没变，它们仍成立）
    connect(m_pCtl, &TemplatePageController::draftRestoredByUndo, this, [fnRewriteModeHint] { fnRewriteModeHint(); });
    // 20261111 ZJH S2（节点设置窗口退役：穴位搬进模板页）：穴位部件的七样动作转给控制器的穴位会话（点按钮那一刻把页上选的编号方式也交过去），
    // 会话里的变化（内容 / 提示 / 忙态 / 核对叠加）推到下一轮同步回部件
    if (CavitySession* pCav = m_pCtl->cavity()) {
        const QPointer<TemplatePageController> pCtlWeak = m_pCtl;   // 20261111 ZJH 弱引用：控制器先没了不悬空
        // 20261111 ZJH 点了「在参考图上示教 / 在当前工作图上示教」：先交编号方式，再派工
        connect(m_pCavityPage, &CavityPage::teachRequested, this, [this, pCtlWeak](bool bOnReference) {
            if (!pCtlWeak || !pCtlWeak->cavity()) return;   // 20261111 ZJH 控制器没了
            pCtlWeak->cavity()->setNumbering(m_pCavityPage->order(), m_pCavityPage->corner());   // 20261111 ZJH 示教回来按它编号
            pCtlWeak->cavity()->teach(bOnReference);    // 20261111 ZJH 派一轮示教
        });
        // 20261111 ZJH 点了「补上这次找到的新件」
        connect(m_pCavityPage, &CavityPage::mergeRequested, this, [pCtlWeak] { if (pCtlWeak && pCtlWeak->cavity()) pCtlWeak->cavity()->merge(); });
        // 20261111 ZJH 点了「按新模型重新归位」
        connect(m_pCavityPage, &CavityPage::relocateRequested, this, [pCtlWeak] { if (pCtlWeak && pCtlWeak->cavity()) pCtlWeak->cavity()->relocate(); });
        // 20261111 ZJH 点了「核对」
        connect(m_pCavityPage, &CavityPage::verifyRequested, this, [pCtlWeak] { if (pCtlWeak && pCtlWeak->cavity()) pCtlWeak->cavity()->verify(); });
        // 20261111 ZJH 表格改一格 / 删 / 手填加 / 重新编号 / 清空：新列表交会话写回（一步撤销）
        connect(m_pCavityPage, &CavityPage::cavitiesEdited, this, [pCtlWeak](const QVector<CavityPt>& vec, const QString& strWhat) {
            if (pCtlWeak && pCtlWeak->cavity()) pCtlWeak->cavity()->edit(vec, strWhat);
        });
        // 20261111 ZJH 容差改了
        connect(m_pCavityPage, &CavityPage::toleranceEdited, this, [pCtlWeak](double dTol) { if (pCtlWeak && pCtlWeak->cavity()) pCtlWeak->cavity()->setTolerance(dTol); });
        connect(pCav, &CavitySession::changed, this, &TemplatePage::scheduleCavitySync);   // 20261111 ZJH 会话变了：部件与大图推到下一轮跟上
        // 20261111 ZJH S2 修（评审重要 3）：页里改的格子 / 容差没写进去（没权限、在忙、写失败）：下一拍把格子与容差框退回方案里的值
        // （不当场退：这个信号可能正是单元格自己的信号里发出来的）
        connect(pCav, &CavitySession::editRejected, this, [this] {
            const QPointer<CavityPage> pPage = m_pCavityPage;   // 20261111 ZJH 守卫：下一拍部件可能已没了
            QTimer::singleShot(0, this, [pPage] { if (pPage) pPage->revertTable(); });
        });
    }
}

// 20261031 ZJH 析构：控件都挂在本页下，随父子关系回收
// 20261104 ZJH P3b：右栏交给宿主时它不在本页下——连它一起删（宿主布局里那一项随删自动摘掉；宿主先没了时守卫指针已空，不碰）。
// 删之前先挡住它和里面编辑器的信号：删的过程中失焦 / 收尾的信号别再回到正在析构的本页
TemplatePage::~TemplatePage() {
    if (!m_bSideOut || !m_pSideHost) return;   // 20261104 ZJH 没交出去：随本页回收
    QWidget* pHost = m_pSideHost.data();       // 20261104 ZJH 交出去的那一块
    pHost->blockSignals(true);                 // 20261104 ZJH 它自己
    for (QWidget* w : pHost->findChildren<QWidget*>()) w->blockSignals(true);   // 20261104 ZJH 里面的编辑器、按钮
    delete pHost;                              // 20261104 ZJH 删掉（从宿主布局里摘下）
}

// 20261031 ZJH 建三栏控件：左清单、中工具条与图、右栏滚动区，并接好页内的全部信号
void TemplatePage::buildUi() {
    auto* pRoot = new QHBoxLayout(this);     // 20261031 ZJH 三栏横排
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pRoot->setSpacing(uiTokens().nSpace3);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)

    // ---- 20261102 ZJH 左栏：清单 + 增删模板（U2 删 BV：品种下拉去掉）----
    auto* pLeft = new QWidget(this);
    m_pLeft = pLeft;              // 20261103 ZJH U4：记下（就地做时藏）
    pLeft->setMinimumWidth(200);  // 20261031 ZJH 左栏最窄
    pLeft->setMaximumWidth(300);  // 20261031 ZJH 左栏最宽（不抢中栏的图）
    auto* pLeftLay = new QVBoxLayout(pLeft);  // 20261031 ZJH 左栏竖排
    pLeftLay->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 左栏不留边距
    pLeftLay->addWidget(sectionLabel(tr("模板清单"), pLeft));  // 20261031 ZJH 小节标题
    m_pTree = new QTreeWidget(pLeft);                      // 20261031 ZJH 模板清单
    m_pTree->setColumnCount(2);     // 20261031 ZJH 两列：名字 | 状态字
    m_pTree->setHeaderHidden(true);                        // 20261031 ZJH 不要表头
    m_pTree->setRootIsDecorated(false);                    // 20261031 ZJH 不画根节点的展开符号
    m_pTree->header()->setStretchLastSection(false);                    // 20261031 ZJH 最后一列不自动拉伸
    m_pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);   // 20261011 ZJH 名字列吃剩下的宽
    m_pTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);     // 20261011 ZJH 状态列定宽（不逐项量内容：老坑）
    m_pTree->setColumnWidth(1, 76);  // 20261031 ZJH 状态列宽
    pLeftLay->addWidget(m_pTree, 1);  // 20261031 ZJH 清单吃左栏剩下的高
    auto* pTplRow = new QHBoxLayout();  // 20261031 ZJH 增删模板一行
    m_pTplRowLay = pTplRow;             // 20261103 ZJH U4：记下（就地做时按钮挪走再挪回）
    m_pBtnAdd = new QPushButton(tr("新增模板"), pLeft);  // 20261031 ZJH 「新增模板」
    m_pBtnAdd->setToolTip(tr("形状匹配再挂一份模板：先停用、训练通过时启用，产线不受影响"));  // 20261031 ZJH 悬停说新增的这份怎么生效
    m_pBtnRemove = new QPushButton(tr("删除模板"), pLeft);           // 20261031 ZJH 「删除模板」
    m_pBtnRemove->setToolTip(tr("删掉选中的这一份（至少留一份；它的版本文件留在盘上）"));  // 20261031 ZJH 悬停说删的是哪份、版本文件留着
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删线上模板不可轻点——红描边红字（悬停红底白字）
    pTplRow->addWidget(m_pBtnAdd);                     // 20261031 ZJH 新增在左
    pTplRow->addWidget(m_pBtnRemove);                  // 20261031 ZJH 删除在右
    pLeftLay->addLayout(pTplRow);                      // 20261031 ZJH 这一行摆进左栏
    pRoot->addWidget(pLeft, 0);                        // 20261031 ZJH 左栏不拉伸

    // ---- 中栏：工具条 + 图 + 状态 ----
    auto* pCenter = new QWidget(this);
    auto* pCenterLay = new QVBoxLayout(pCenter);  // 20261031 ZJH 中栏竖排
    pCenterLay->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 中栏不留边距
    // 20261103 ZJH U4 就地做：页顶一行「模板 · 工具」[几份模板下拉] [新增模板][删除模板] [工具面板]；整页做时露返回按钮
    m_pEmbedRow = new QWidget(pCenter);
    m_pEmbedRowLay = new QHBoxLayout(m_pEmbedRow);
    m_pEmbedRowLay->setContentsMargins(0, 0, 0, 0);   // 20261103 ZJH 不留边距（贴着工具条）
    m_pBtnBack = new QPushButton(m_pEmbedRow);         // 20261103 ZJH 返回（字由宿主给）
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261103 ZJH ‹ 图标 + 字（同工作区的返回按钮）
    m_pEmbedTitle = new ElidedChip(m_pEmbedRow);       // 20261103 ZJH 「模板 · 工具名」
    QFont fontEmbed = m_pEmbedTitle->font();           // 20261103 ZJH 在现有字体上改
    fontEmbed.setBold(true);                           // 20261103 ZJH 粗体：一眼看出在做哪个工具的模板
    m_pEmbedTitle->setFont(fontEmbed);                 // 20261103 ZJH 设回才生效
    m_pEntryCombo = new QComboBox(m_pEmbedRow);        // 20261103 ZJH 几份模板的下拉
    installWheelGuard(m_pEntryCombo);                  // 20261112 ZJH 走查修复二评审建议 8：不在滚动区里，但鼠标路过滚一格就换模板——没焦点不吃滚轮
    m_pEntryCombo->setToolTip(tr("这个工具挂了几份模板：选一份来做"));
    m_pBtnWorkspace = new QPushButton(tr("工具面板"), m_pEmbedRow);   // 20261103 ZJH 换回这个工具的工作区
    m_pBtnWorkspace->setToolTip(tr("换到这个工具的工作区：输入图、连线、结果、触发都在那里（左上「‹ 模板」回来）"));
    m_pEmbedRowLay->addWidget(m_pBtnBack, 0);          // 20261103 ZJH 返回在最左
    m_pEmbedRowLay->addWidget(m_pEmbedTitle, 1);       // 20261103 ZJH 标题吃剩下的宽
    m_pEmbedRowLay->addWidget(m_pEntryCombo, 0);       // 20261103 ZJH 下拉
    m_pEmbedRowLay->addWidget(m_pBtnWorkspace, 0);     // 20261103 ZJH 「工具面板」在最右（增删模板就地做时插到它前面）
    pCenterLay->addWidget(m_pEmbedRow);                // 20261103 ZJH 摆在中栏最上
    m_pEmbedRow->hide();       // 20261103 ZJH 缺省藏起（整页、没有返回）
    m_pBtnBack->hide();        // 20261103 ZJH 宿主给了字才露
    m_pEntryCombo->hide();     // 20261103 ZJH 两份以上才露
    m_pBtnWorkspace->hide();   // 20261103 ZJH 就地做才露
    connect(m_pBtnWorkspace, &QPushButton::clicked, this, &TemplatePage::workspaceRequested);   // 20261103 ZJH 直接转发给宿主
    connect(m_pBtnBack, &QPushButton::clicked, this, &TemplatePage::backRequested);             // 20261103 ZJH 直接转发给宿主
    // 20261103 ZJH 换了一份模板：收起图上编辑，选中那一份，按工具重挂（同左栏清单换选中）
    connect(m_pEntryCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl || nIndex < 0) return;   // 20261103 ZJH 程序化改 / 没有控制器 / 清空：不理
        const QString strKey = m_pEntryCombo->itemData(nIndex).toString();   // 20261103 ZJH 那一份的键
        if (strKey.isEmpty() || (m_pCtl->current() && m_pCtl->current()->key() == strKey)) return;   // 20261103 ZJH 已经是它
        endTouch();           // 20261103 ZJH 取样收掉
        endRoiUi();           // 20261103 ZJH 收起模型框手柄
        endRegionSession();   // 20261103 ZJH 收掉区域会话（不提交）
        m_pCtl->select(strKey);   // 20261103 ZJH 选中那一份
        applyTool();              // 20261103 ZJH 按当前工具挂编辑
    });
    // 20261011 ZJH Q3-T6 现场改模板：页顶一行「现场改模板 · 工位」+「收起」（只在生产精简态露）
    auto* pProdRow = new QHBoxLayout();
    m_pProdTitle = new ElidedChip(pCenter);       // 20261031 ZJH 精简态标题
    QFont fProd = m_pProdTitle->font();           // 20261031 ZJH 在标题现有字体上改
    fProd.setBold(true);  // 20261031 ZJH 精简态标题用粗体，一眼看出在现场改模板
    m_pProdTitle->setFont(fProd);                 // 20261031 ZJH 粗体字体设回标题才生效
    m_pBtnCollapse = new QPushButton(tr("收起"), pCenter);  // 20261031 ZJH 「收起」按钮
    m_pBtnCollapse->setToolTip(tr("收起模板制作，回到生产画面（没训练的改动留在草稿里）"));  // 20261031 ZJH 悬停说收起后草稿还在
    pProdRow->addWidget(m_pProdTitle, 1);                 // 20261031 ZJH 标题吃剩下的宽
    pProdRow->addWidget(m_pBtnCollapse, 0);               // 20261031 ZJH 按钮在行尾
    pCenterLay->addLayout(pProdRow);                      // 20261031 ZJH 这一行摆在中栏顶上
    m_pProdTitle->hide();  // 20261031 ZJH 缺省藏起（只在精简态露）
    m_pBtnCollapse->hide();  // 20261031 ZJH 缺省藏起
    connect(m_pBtnCollapse, &QPushButton::clicked, this, &TemplatePage::collapseRequested);  // 20261031 ZJH 点「收起」直接转发给宿主
    auto* pBar = new QHBoxLayout();  // 20261031 ZJH 工具条一行
    m_pToolLabel = new QLabel(tr("工具"), pCenter);  // 20261031 ZJH 「工具」字样（20261104 ZJH P3b：记下——就地做时卡有自己的标题，它藏）
    pBar->addWidget(m_pToolLabel);                   // 20261104 ZJH P3b：摆在最前（整页做时同原来）
    // 20261104 ZJH P3b（设计 §4 P3「顶上一行工具按钮收成『画模板』卡」，原型 shapePage 的「画模板」卡）：
    // 模型框 / 掩模 / 负区域 / 原点 / 擦边 + 重新框 / 取样都装进这张卡；就地做时露卡标题与描边，整页 / 现场改模板照旧一排（卡没有边、没有标题）
    m_pDrawCard = new QFrame(pCenter);
    m_pDrawCard->setObjectName(QStringLiteral("tplDrawCard"));   // 20261104 ZJH 样式表与用例按名字找
    auto* pCardL = new QVBoxLayout(m_pDrawCard);   // 20261104 ZJH 卡里竖排：标题行、按钮行
    pCardL->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 缺省贴边（就地做时 applyDrawCardChrome 留边）
    pCardL->setSpacing(uiTokens().nSpace1);        // 20261104 ZJH 标题与按钮之间 4
    m_pDrawHead = new QWidget(m_pDrawCard);        // 20261104 ZJH 卡标题行
    auto* pHeadL = new QHBoxLayout(m_pDrawHead);   // 20261104 ZJH 横排：标题、一句说明
    pHeadL->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 不留边
    pHeadL->setSpacing(uiTokens().nSpace2);        // 20261104 ZJH 标题与说明之间 8
    auto* pCardTitle = new QLabel(tr("画模板"), m_pDrawHead);   // 20261104 ZJH 卡标题（原型 .cl）
    m_pDrawTitle = pCardTitle;                                   // 20261105 ZJH P6-2 记下（几何定位写「调定位」）
    pCardTitle->setObjectName(QStringLiteral("tplDrawCardTitle"));   // 20261104 ZJH 用例按名字找
    applyFontRole(pCardTitle, FontRole::Caption);                    // 20261104 ZJH 辅助字号（同工作区卡片名）
    // 20261104 ZJH 一句说明（次要色）：框、掩模、负区域、原点画了进草稿，点「训练」才生效；擦边调机时马上重训——细的放悬停
    auto* pCardHint = new QLabel(tr("在图上画；画好点「训练」"), m_pDrawHead);
    m_pDrawHint = pCardHint;                                     // 20261105 ZJH P6-2 记下（几何定位换说法）
    pCardHint->setObjectName(QStringLiteral("tplDrawCardHint"));     // 20261104 ZJH 样式表按名字上次要色
    applyFontRole(pCardHint, FontRole::Caption);                     // 20261104 ZJH 辅助字号
    // 20261104 ZJH 悬停说全（20261104 ZJH P5-6：掩模每一笔也在调机时马上重训）
    m_pDrawHead->setToolTip(tr("模型框、定位点画了先进草稿，点「训练」才生效（回测、留版本）；掩模（三种颜色）、擦边在调机时马上重训"));
    pHeadL->addWidget(pCardTitle);   // 20261104 ZJH 标题在左
    pHeadL->addWidget(pCardHint);    // 20261104 ZJH 说明跟着
    pHeadL->addStretch(1);           // 20261104 ZJH 靠左
    pCardL->addWidget(m_pDrawHead);  // 20261104 ZJH 标题行在上
    m_pDrawHead->hide();             // 20261104 ZJH 缺省藏（整页做照旧；就地做才露）
    auto* pToolsL = new QHBoxLayout();         // 20261104 ZJH 按钮行
    pToolsL->setContentsMargins(0, 0, 0, 0);   // 20261104 ZJH 不留边
    pCardL->addLayout(pToolsL);                // 20261104 ZJH 按钮行在下
    pBar->addWidget(m_pDrawCard);              // 20261104 ZJH 卡摆进工具条（训练 / 放弃改动在它右边，照旧）
    m_pToolGroup = new QButtonGroup(this);           // 20261031 ZJH 工具按钮组
    m_pToolGroup->setExclusive(true);                // 20261031 ZJH 互斥：同时只按下一颗
    m_pBtnBox = new QPushButton(tr("模型框"), m_pDrawCard);       // 20261031 ZJH 「模型框」（20261104 ZJH P3b：父改成画模板卡）
    m_pBtnMask = new QPushButton(tr("掩模"), m_pDrawCard);       // 20261031 ZJH 「掩模」
    m_pBtnOrigin = new QPushButton(tr("定位点"), m_pDrawCard);     // 20261031 ZJH 「原点」
    m_pBtnClutter = new QPushButton(tr("负区域"), m_pDrawCard);   // 20261011 ZJH Q2c-T10
    m_pBtnErase = new QPushButton(tr("擦边"), m_pDrawCard);       // 20261026 ZJH P2-t5
    m_pBtnSearch = new QPushButton(tr("搜索框"), m_pDrawCard);    // 20261106 ZJH 现场简化 P1c：只在框里找
    // 20261031 ZJH 按钮与工具编号的对照表
    const std::pair<QPushButton*, TplTool> arrTools[] = {{m_pBtnBox, TplTool::Box}, {m_pBtnMask, TplTool::Mask},
                                                         {m_pBtnClutter, TplTool::Clutter}, {m_pBtnOrigin, TplTool::Origin}, {m_pBtnErase, TplTool::Erase},
                                                         {m_pBtnSearch, TplTool::Search}};
    // 20261031 ZJH 逐颗设成可按下、编进按钮组、摆进工具条
    for (const auto& [p, eTool] : arrTools) {
        p->setCheckable(true);  // 20261031 ZJH 可按下
        m_pToolGroup->addButton(p, static_cast<int>(eTool));   // 20261011 ZJH 编号 = TplTool 的值（摆放顺序与编号无关）
        pToolsL->addWidget(p);  // 20261031 ZJH 摆进工具条（20261104 ZJH P3b：画模板卡的按钮行）
    }
    // 20261104 ZJH P5-6：负区域并进掩模工具（VisionPro 的「不关注但计分」那一色）——这一颗不再露；按钮与编号留着（工作台「编辑负区域」仍按 Clutter 进来，进来就是掩模工具、颜色选好黄）
    m_pBtnClutter->hide();
    m_pBtnBox->setToolTip(tr("拖手柄改模型框；改了要训练，回测通过才生效"));  // 20261031 ZJH 模型框按钮的悬停说明
    // 20261031 ZJH 掩模按钮的悬停说明
    // 20261104 ZJH P5-6 照 VisionPro 掩模编辑器改说法
    m_pBtnMask->setToolTip(tr("涂掩模：不关注（红，不参与建模）、不关注但计分（黄，这里有边缘会压低分数）、关注（擦掉）；按住拖就涂，每一笔都能撤销，调机时马上重训"));
    // 20261106 ZJH 现场简化 P2：「原点」改名「定位点」，说清是什么、怎么摆
    m_pBtnOrigin->setToolTip(tr("定位点：找到 Mark 时报的就是这个点。在图上点一下把它摆过去，或点「放到图形中心」；改了要训练"));
    m_pBtnOriginCenter = new QPushButton(tr("放到图形中心"), m_pDrawCard);   // 20261106 ZJH 按框里的形状算中心
    m_pBtnOriginCenter->setToolTip(tr("把定位点放到框里那个形状的中心（与框画得正不正无关）；改了要训练"));
    pToolsL->addWidget(m_pBtnOriginCenter);   // 20261106 ZJH 只在定位点工具下露
    connect(m_pBtnOriginCenter, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;       // 20261106 ZJH 没有控制器：不理
        m_pCtl->centerOrigin();    // 20261106 ZJH 进草稿（算不出控制器自己说原因）
        showImage();               // 20261106 ZJH 十字跟着画
    });
    // 20261031 ZJH 擦边按钮的悬停说明
    m_pBtnErase->setToolTip(tr("在训练图上点模型的边（绿色轮廓）：短的整条、长的那一段去掉（落到掩模里），对比度锁住、原点不动，调机时马上重训"));
    // 20261106 ZJH 现场简化 P1c：搜索框——画了马上生效（不用训练）；图上一样的东西不止一处时靠它只认框里的那一个
    m_pBtnSearch->setToolTip(tr("搜索框：只在框里找。拖一个框马上生效（不用训练），拖手柄再调；图上有好几个一样的东西时用它只认框里那一个"));
    m_pBtnSearchClear = new QPushButton(tr("整幅图"), m_pDrawCard);   // 20261106 ZJH 清掉搜索框
    m_pBtnSearchClear->setToolTip(tr("清掉搜索框，回到整幅图里找（马上生效）"));
    pToolsL->addWidget(m_pBtnSearchClear);   // 20261106 ZJH 跟在工具按钮后面（只在搜索框工具、且有框时露）
    connect(m_pBtnSearchClear, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;           // 20261106 ZJH 没有控制器：不理
        m_pCtl->setSearchBox(QVariantMap());   // 20261106 ZJH 回整幅图
        m_strRoiKey.clear();           // 20261106 ZJH 手柄重挂（没框了：进拖框态）
        applyTool();
        showImage();
    });
    m_pBtnRedraw = new QPushButton(tr("重新框"), m_pDrawCard);    // 20261031 ZJH 「重新框」（20261104 ZJH P3b：父改成画模板卡）
    m_pBtnRedraw->setToolTip(tr("在图上按住拖出一个新的模型框"));            // 20261031 ZJH 悬停说怎么拖
    pToolsL->addWidget(m_pBtnRedraw);  // 20261031 ZJH 摆进工具条（20261104 ZJH P3b：画模板卡的按钮行）
    // 20261105 ZJH P6-2 几何定位改哪个搜索框（找顶点两个框；单框不露）：选了一项手柄挂到那个框上
    m_pLocRoi = new QComboBox(m_pDrawCard);
    installWheelGuard(m_pLocRoi);   // 20261112 ZJH 走查修复二评审建议 8：没焦点不吃滚轮（路过滚一格就换定位框）
    m_pLocRoi->setObjectName(QStringLiteral("tplLocRoi"));   // 20261105 ZJH 用例按名字找
    m_pLocRoi->setToolTip(tr("改哪个搜索框：选了就把手柄挂到那个框上"));
    m_pLocRoi->hide();                                       // 20261105 ZJH 缺省藏（几何定位且不止一个框才露）
    connect(m_pLocRoi, qOverload<int>(&QComboBox::activated), this, [this](int) {
        if (m_bSyncing || !m_pCtl) return;                   // 20261105 ZJH 程序化改：不理
        m_pCtl->setLocatorRoi(m_pLocRoi->currentData().toString());   // 20261105 ZJH 换框（控制器发 changed）
        m_strRoiKey.clear();                                 // 20261105 ZJH 手柄要重挂
        applyTool();                                         // 20261105 ZJH 挂到新的框上
    });
    pToolsL->addWidget(m_pLocRoi);
    // 20261021 ZJH Q16b-P3「取样」：匹配条目的模型框，鼠标停在件上看建议、单击当草稿框（训练仍由用户点，取舍 B-b）
    m_pBtnTouch = new QPushButton(tr("取样"), m_pDrawCard);   // 20261104 ZJH P3b：父改成画模板卡
    m_pBtnTouch->setCheckable(true);  // 20261031 ZJH 可按下（开关）
    pToolsL->addWidget(m_pBtnTouch);  // 20261031 ZJH 摆进工具条（20261104 ZJH P3b：画模板卡的按钮行）
    // 20261104 ZJH P3b：各颗起对象名（用例按名字找；字随界面语言变）
    for (const auto& [p, strName] : {std::pair<QPushButton*, const char*>{m_pBtnBox, "tplTool:box"}, {m_pBtnMask, "tplTool:mask"}, {m_pBtnClutter, "tplTool:clutter"},
                                     {m_pBtnOrigin, "tplTool:origin"}, {m_pBtnErase, "tplTool:erase"}, {m_pBtnRedraw, "tplRedraw"}, {m_pBtnTouch, "tplTouch"},
                                     {m_pBtnSearch, "tplTool:search"}, {m_pBtnSearchClear, "tplSearchClear"}, {m_pBtnOriginCenter, "tplOriginCenter"}}) {
        p->setObjectName(QLatin1String(strName));   // 20261104 ZJH 对象名
    }
    // 20261104 ZJH P3b：卡的描边、次要色随主题换
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyDrawCardChrome(); });
    m_pTouchEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);   // 20261021 ZJH 取样时 Esc 退出
    m_pTouchEsc->setContext(Qt::WidgetWithChildrenShortcut);            // 20261031 ZJH 本页或子控件有焦点时才触发
    m_pTouchEsc->setObjectName(QStringLiteral("tplTouchEsc"));          // 20261104 ZJH P5-6：页上还有涂抹那个 Esc，各起名字（用例按名字找）
    m_pTouchEsc->setEnabled(false);                                     // 20261021 ZJH 平时关着
    pBar->addStretch(1);  // 20261031 ZJH 弹簧：后面的靠右
    m_pBtnTrain = new QPushButton(tr("训练"), pCenter);               // 20261031 ZJH 「训练」
    m_pBtnTrain->setProperty("primary", true);                      // 20261031 ZJH 标成主按钮（样式表按属性着色）
    // 20261031 ZJH 悬停说训练怎么生效（20261102 ZJH 第 1 刀 P1d：调机态是「变差也照用、标红」（P2t-5），原写「通过才生效、不过线上照旧」）
    m_pBtnTrain->setToolTip(tr("用当前这张图训练：自动拿最近的生产图回测、留一个版本；比之前差也照样换上并标红（训练图上都找不到才不换），后悔用「撤回」或 Ctrl+Z"));
    m_pBtnDiscard = new QPushButton(tr("放弃改动"), pCenter);           // 20261031 ZJH 「放弃改动」
    m_pBtnStop = new QPushButton(tr("停止"), pCenter);                // 20261031 ZJH 「停止」
    m_pBtnStop->setVisible(false);  // 20261031 ZJH 缺省藏起（忙时才露）
    // 20261106 ZJH 现场简化 P4（用户 11-06「去掉全部开始在模板界面中保留测试功能」）：「测试」——现拍一张（不钉调机图、不动平台），用线上那份找一次
    m_pBtnTest = new QPushButton(tr("测试"), pCenter);
    m_pBtnTest->setObjectName(QStringLiteral("tplTest"));   // 20261106 ZJH 用例按名字找
    pBar->addWidget(m_pBtnTest);    // 20261106 ZJH 摆在「训练」前面
    pBar->addWidget(m_pBtnTrain);   // 20261031 ZJH 摆进工具条
    pBar->addWidget(m_pBtnDiscard);              // 20261031 ZJH 摆进工具条
    pBar->addWidget(m_pBtnStop);                 // 20261031 ZJH 摆进工具条
    // 20261106 ZJH 现场简化 P3：位置条——同一装配工位的全部位置一排（训没训写在按钮上），点一下换过去；不是装配的位置时藏
    m_pPosStrip = new QWidget(pCenter);
    m_pPosStrip->setObjectName(QStringLiteral("tplPosStrip"));   // 20261106 ZJH 用例 / 样式按名字找
    auto* pPosLay = new QHBoxLayout(m_pPosStrip);                 // 20261106 ZJH 横排
    pPosLay->setContentsMargins(0, 0, 0, 0);
    pPosLay->setSpacing(uiTokens().nSpace1);
    pPosLay->addWidget(new QLabel(tr("位置"), m_pPosStrip));       // 20261106 ZJH 「位置」字样
    pPosLay->addStretch(1);                                        // 20261106 ZJH 按钮插在弹簧前面
    m_pPosStrip->hide();
    pCenterLay->addWidget(m_pPosStrip);          // 20261106 ZJH 摆在工具条上面
    pCenterLay->addLayout(pBar);                 // 20261031 ZJH 工具条摆进中栏
    buildMaskBar(pCenterLay);                    // 20261104 ZJH P5-6 涂抹条（掩模工具开着才露）
    // 20261101 ZJH P1-2：图像来源单独一排（工具条已满，原来下拉挤在训练按钮左边）——「图像 [来源▾] 从文件打开… 上一张 下一张 图：…」
    auto* pSrcRow = new QHBoxLayout();           // 20261101 ZJH 图像来源这一排
    pSrcRow->addWidget(new QLabel(tr("图像"), pCenter));                 // 20261031 ZJH 「图像」字样
    m_pSource = new QComboBox(pCenter);  // 20261031 ZJH 图像来源下拉
    installWheelGuard(m_pSource);        // 20261112 ZJH 走查修复二评审建议 8：没焦点不吃滚轮（路过滚一格就换来源、换图）
    // 20261011 ZJH 下标 = TplImageSource 的值（20261101 ZJH P1-2：加「本地文件」，只往后加）
    m_pSource->addItems({tr("训练图"), tr("当前帧"), tr("最近一张 NG 图"), tr("本地文件"), tr("合成 / 装入的图")});   // 20261111 ZJH S3：加「合成 / 装入的图」（标准形状合成的那张 / 装模板包装进来的参考图）
    // 20261031 ZJH 悬停说换图的用处
    m_pSource->setToolTip(tr("换一张图看模板在别的图上框得准不准；点「训练」就用这一张当训练图"));
    pSrcRow->addWidget(m_pSource);       // 20261101 ZJH 摆进图像来源这一排
    m_pBtnOpenFile = new QPushButton(tr("从文件打开…"), pCenter);                    // 20261101 ZJH P1-2：选一张盘上的图
    m_pBtnOpenFile->setIcon(themedIcon(QString::fromLatin1(icons::kFolderOpen)));   // 20261101 ZJH 打开图标 + 字（同节点设置条的写法）
    m_pBtnOpenFile->setToolTip(tr("从盘上选一张图来看、来训练（从图像源的文件夹开始找）"));   // 20261101 ZJH 悬停说用处
    m_pBtnPrevImage = new QPushButton(tr("上一张"), pCenter);                         // 20261101 ZJH P1-2：同目录前一张
    m_pBtnPrevImage->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));  // 20261101 ZJH 左箭头图标 + 字
    m_pBtnPrevImage->setToolTip(tr("同一文件夹里的前一张（按文件名排，到头接着从最后一张来）"));   // 20261101 ZJH 悬停说怎么翻
    m_pBtnNextImage = new QPushButton(tr("下一张"), pCenter);                         // 20261101 ZJH P1-2：同目录后一张
    m_pBtnNextImage->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));  // 20261101 ZJH 右箭头图标 + 字
    m_pBtnNextImage->setToolTip(tr("同一文件夹里的后一张（按文件名排，到头接着从第一张来）"));   // 20261101 ZJH 悬停说怎么翻
    pSrcRow->addWidget(m_pBtnOpenFile);   // 20261101 ZJH 紧跟来源下拉
    pSrcRow->addWidget(m_pBtnPrevImage);  // 20261101 ZJH 上一张
    pSrcRow->addWidget(m_pBtnNextImage);  // 20261101 ZJH 下一张
    m_pImageCaption = new ElidedChip(pCenter);   // 20261011 ZJH 看的是哪张图（换来源后人要知道眼前是哪张）
    pSrcRow->addWidget(m_pImageCaption, 1);      // 20261101 ZJH 吃这一排剩下的宽（会让路，不撑宽中栏）
    pCenterLay->addLayout(pSrcRow);              // 20261101 ZJH 这一排摆在工具条下
    m_pStrip = new PreviewStrip(pCenter);   // 20261011 ZJH 自己的一份（原生 HALCON 窗口），只建这一次
    pCenterLay->addWidget(m_pStrip, 1);           // 20261031 ZJH 图吃中栏剩下的高
    m_pEffect = new TemplateEffectBar(pCenter);   // 20261026 ZJH P2-t2（D-p）：图下沿分数条 / 角度刻度 / 信息
    pCenterLay->addWidget(m_pEffect);             // 20261031 ZJH 摆在图下
    m_pProgress = new QProgressBar(pCenter);      // 20261031 ZJH 回测进度条
    m_pProgress->setVisible(false);               // 20261031 ZJH 缺省藏起
    m_pProgress->setTextVisible(true);            // 20261031 ZJH 进度条上显示百分比文字
    pCenterLay->addWidget(m_pProgress);           // 20261031 ZJH 摆进中栏
    m_pStatus = new QLabel(pCenter);              // 20261031 ZJH 状态行
    m_pStatus->setWordWrap(true);   // 20261011 ZJH 长句折行（不撑宽中栏）
    pCenterLay->addWidget(m_pStatus);             // 20261031 ZJH 摆进中栏
    m_pHint = new QLabel(pCenter);                // 20261031 ZJH 提示行
    m_pHint->setWordWrap(true);                   // 20261031 ZJH 长句折行
    pCenterLay->addWidget(m_pHint);               // 20261031 ZJH 摆进中栏
    pRoot->addWidget(pCenter, 1);                 // 20261031 ZJH 中栏吃剩下的宽

    // ---- 右栏：可滚动的内容（按签名重建）----
    m_pSideScroll = new QScrollArea(this);
    m_pSideScroll->setWidgetResizable(true);  // 20261031 ZJH 内容随滚动区宽度伸缩
    m_pSideScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不画边框
    m_pSideScroll->setMinimumWidth(260);            // 20261031 ZJH 右栏最窄
    m_pSideScroll->setMaximumWidth(360);            // 20261031 ZJH 右栏最宽
    m_pSideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // 20261031 ZJH 不要横向滚动条（内容自己折行）
    // 20261104 ZJH P3b：右栏内容的常驻容器——滚动区里装它、按签名重建的内容换在它里面（原来每次 setWidget 换一份）；
    // 交给整页右栏时整个换父（普通部件，不含原生 HALCON 窗口）
    m_pSideHost = new QWidget();
    m_pSideHost->setObjectName(QStringLiteral("tplSideHost"));   // 20261104 ZJH 用例按名字找
    auto* pHostL = new QVBoxLayout(m_pSideHost);   // 20261104 ZJH 竖排：只放此刻那一份内容
    pHostL->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 在本页时贴边（交出去时 setSideHandedOut 留边，与整页右栏的参数面板对齐）
    pHostL->setSpacing(0);                         // 20261104 ZJH 不留缝
    m_pSideScroll->setWidget(m_pSideHost);         // 20261104 ZJH 装进滚动区（只此一次，之后换内容不换它）
    // 20261111 ZJH S2：「穴位」区——常驻在右栏容器里、排在按签名重建的那份内容后面（rebuildSide 的 fnInstall 每次把它挪回最后）。
    // 复用节点设置窗口里的 CavityPage 部件本身（不重写表格）；只三个匹配的条目露，别的条目整块藏。右栏本来就竖向滚动，表格给够 8 行的高度
    m_pCavityBox = new QWidget(m_pSideHost);                       // 20261111 ZJH 容器
    m_pCavityBox->setObjectName(QStringLiteral("tplCavityBox"));   // 20261111 ZJH 用例按名字找
    auto* pCavL = new QVBoxLayout(m_pCavityBox);                   // 20261111 ZJH 竖排：开关 + 部件
    pCavL->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261111 ZJH 左右各 4（同右栏内容），上下不留
    pCavL->setSpacing(uiTokens().nSpace1);                         // 20261111 ZJH 开关与部件之间的缝
    m_pCavityToggle = new QPushButton(tr("穴位"), m_pCavityBox);   // 20261111 ZJH 开合开关（像一行可点的小节标题）
    m_pCavityToggle->setObjectName(QStringLiteral("tplCavityToggle"));   // 20261111 ZJH 对象名（用例按名找）
    m_pCavityToggle->setFlat(true);                                 // 20261111 ZJH 扁平按钮
    QFont fontCavity = m_pCavityToggle->font();                     // 20261111 ZJH 开关现有的字体：在它上面改，只动粗细（同小节标题）
    fontCavity.setBold(true);                                       // 20261111 ZJH 小节标题用粗体，和下面的部件分开
    m_pCavityToggle->setFont(fontCavity);                           // 20261111 ZJH 粗体字体设回开关才生效
    m_pCavityToggle->setIcon(themedIcon(QString::fromLatin1(icons::kChevronDown)));   // 20261111 ZJH 展开着：箭头朝下
    m_pCavityToggle->setLayoutDirection(Qt::RightToLeft);           // 20261111 ZJH 箭头摆在字后面（同「高级」开关）
    m_pCavityPage = new CavityPage(m_pCavityBox);                   // 20261111 ZJH 穴位部件（窗口里那个，原样）
    m_pCavityPage->setMinTableRows(8);                              // 20261111 ZJH 表格至少露 8 行（6~8 个穴一眼看全；再多部件自己滚）
    pCavL->addWidget(m_pCavityToggle);                              // 20261111 ZJH 开关摆在上
    pCavL->addWidget(m_pCavityPage);                                // 20261111 ZJH 部件摆在下
    // 20261111 ZJH 点开关：展开 / 收起，箭头跟着换（右栏重建时保持）
    connect(m_pCavityToggle, &QPushButton::clicked, this, [this] {
        if (!m_pCavityPage || m_strCavityNode.isEmpty()) return;    // 20261111 ZJH 部件没了 / 没对着节点
        const bool bOpenNow = m_pCavityPage->isVisibleTo(m_pCavityBox);   // 20261111 ZJH 此刻展开着没有
        m_mapCavityOpen.insert(m_strCavityNode, !bOpenNow);         // 20261111 ZJH 切换并记在这个节点上（换条目再回来还是这样）
        syncCavity();                                               // 20261111 ZJH 部件与箭头随之跟上
    });
    // 20261111 ZJH S3：「更多」区——存 / 装模板包、标准形状、金字塔层滑块（原来只有节点设置窗口里的建模页与模板浏览窗才有）。排在重建的那份内容与穴位区之间；缺省收起
    // 20261111 ZJH S3 修（评审 I5）：多模板那一份的「名字框 + 产线启用」做成常驻控件，不随右栏签名重建。原来随右栏重建时，有焦点打过字的名字框被 hide 同步发
    // editingFinished，把半截名字当成改名提交（还发生在 fnInstall 中途）；现在只在内容变时 setText / setChecked，槽里再防「不可见 / 不是这一行对着的那一条 / 正在程序化同步」的误提交
    m_pTplRow = new QWidget(m_pSideHost);   // 20261111 ZJH 整行（名字框 + 产线启用勾）：右栏容器里常驻，不随右栏重建
    m_pTplRow->setObjectName(QStringLiteral("tplTplRow"));   // 20261111 ZJH 用例按名字找
    auto* pTplRowL = new QHBoxLayout(m_pTplRow);             // 20261111 ZJH 横排：标签、名字框、启用勾
    pTplRowL->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261111 ZJH 左右各 4（同右栏内容）
    pTplRowL->setSpacing(uiTokens().nSpace1);   // 20261111 ZJH 控件间隔
    pTplRowL->addWidget(new QLabel(tr("本份模板"), m_pTplRow));   // 20261111 ZJH 行首说明字
    m_pTplName = new QLineEdit(m_pTplRow);                   // 20261111 ZJH 名字框
    m_pTplName->setObjectName(QStringLiteral("tplTplName"));   // 20261111 ZJH 用例按名字找
    m_pTplName->setToolTip(tr("这一份模板的名字（查找结果里就报这个名字）：改完回车生效，可撤销；重名、空名、all / best 会被拒"));   // 20261111 ZJH 悬停说明：改名规则
    m_pTplOn = new QCheckBox(tr("产线启用"), m_pTplRow);     // 20261111 ZJH 启用勾
    m_pTplOn->setObjectName(QStringLiteral("tplTplOn"));   // 20261111 ZJH 用例按名字找
    m_pTplOn->setToolTip(tplOnTip());   // 20261111 ZJH 悬停说明：启用 / 停用的意思（20261112 ZJH 文字只写在 tplOnTip 一处）
    pTplRowL->addWidget(m_pTplName, 1);   // 20261111 ZJH 名字框吃剩余宽度
    pTplRowL->addWidget(m_pTplOn, 0);   // 20261111 ZJH 启用勾取自己的宽度
    pHostL->insertWidget(0, m_pTplRow);   // 20261111 ZJH 摆在右栏容器最上面（之后右栏内容、「更多」区、穴位区依次往下接）
    m_pTplWarn = new QLabel(tr("这一份已启用但还没训练：产线装参数会失败。请先训练，或取消启用"), m_pSideHost);   // 20261112 ZJH P1b I4：红字提示，摆在名字行下面
    m_pTplWarn->setObjectName(QStringLiteral("tplTplWarn"));   // 20261112 ZJH 用例按名字找
    m_pTplWarn->setWordWrap(true);                             // 20261112 ZJH 右栏窄：整句换行
    m_pTplWarn->setProperty("level", 3);                       // 20261112 ZJH 主题按级别上色（同提示行：3 = 错误红）
    m_pTplWarn->hide();                                        // 20261112 ZJH 平时藏着，syncTemplateRow 按条目露
    pHostL->insertWidget(1, m_pTplWarn);                       // 20261112 ZJH 紧挨名字行下面
    m_pTplRow->hide();                    // 20261111 ZJH 先藏着：选中多模板的某一份才露（syncTemplateRow）
    // 20261111 ZJH 敲了字：记下「有没提交的字」（同步时不冲掉）
    connect(m_pTplName, &QLineEdit::textEdited, this, [this] { m_bTplNameDirty = true; });   // 20261111 ZJH 用户敲了字才发（程序化 setText 不发）：记下有没提交的字
    // 20261111 ZJH 回车 / 失焦：改名。被拒（重名 / 没权限）名字框回到真名字
    // 20261112 ZJH S3e：失焦那一刻当场记下「对着的键 + 打的字」，推迟一拍再提交，提交落在**打字时对着的那一份**上（用鼠标点清单里另一份 / 点按钮时，失焦先于选中变化，
    // 随后选中换走、这一行被重建——只记「现在选中的」会把打的字静默丢掉）。推迟一拍是为了分清「点别处」与「整页被藏起」（切页签 / 就地做切回工作区）：
    // 藏起整页时有焦点的名字框先失焦发 editingFinished，那一刻页还「可见」，同步判拦不住；推迟一拍后页已藏起，不提交。
    // 程序化重排（syncTemplateRow 里藏这一行 / 改字）引起的失焦由 m_bTplRowSyncing 挡住：不是用户点了别处，半截的名字不提交
    connect(m_pTplName, &QLineEdit::editingFinished, this, [this] {
        if (m_bTplRowSyncing || !m_pCtl || !m_pTplName || m_strTplRowKey.isEmpty()) return;   // 20261112 ZJH 程序化同步中 / 没有控制器 / 这一行没对着谁：不提交
        const QString strKey = m_strTplRowKey;      // 20261112 ZJH 打字时这一行对着的条目键
        const QString strText = m_pTplName->text();   // 20261112 ZJH 打的字
        QTimer::singleShot(0, this, [this, strKey, strText] {
            if (!m_pCtl || !isVisible()) return;   // 20261112 ZJH 控制器没了 / 整页已被藏起：不提交
            const TemplateEntry* pTarget = nullptr;   // 20261112 ZJH 打字时对着的那一份（此刻可能已不是选中的）
            for (const TemplateEntry& x : m_pCtl->entries().vecEntries) {   // 20261112 ZJH 逐个条目比键
                if (x.key() == strKey && x.nTemplate >= 0) pTarget = &x;
            }
            if (!pTarget) return;   // 20261112 ZJH 那一份已经不在了（被删 / 换了方案）：不提交
            const bool bRowIsTarget = strKey == m_strTplRowKey;   // 20261112 ZJH 这一行此刻还对着它（选中没换走）
            if (strText.trimmed() == pTarget->strTemplate) {   // 20261111 ZJH 没改（失焦也会发）
                if (bRowIsTarget) m_bTplNameDirty = false;
                return;
            }
            const bool bOk = m_pCtl->renameTemplateOf(strKey, strText);   // 20261112 ZJH 改名（被拒时控制器已说原因）
            if (bOk) {   // 20261111 ZJH S3c（评审建议 8）：改成了才收取样与涂抹会话——被拒的改名不白收掉人正在涂的
                endTouch();
                endRegionSession();
            }
            if (!bRowIsTarget || !m_pTplName) return;   // 20261112 ZJH 选中已换走（这一行现在是别的条目的，不碰它）/ 名字框没了
            m_bTplNameDirty = false;   // 20261111 ZJH 这次提交处理完：没有未提交的字了
            const TemplateEntry* pAfter = m_pCtl->current();   // 20261111 ZJH 改名后（成了是新键）选中的条目
            m_bTplRowSyncing = true;   // 20261111 ZJH 程序化改这一行：期间不回发
            if (pAfter && pAfter->nTemplate >= 0) {   // 20261111 ZJH 改名后（成了是新键）选中的还是多模板的一份
                m_strTplRowKey = pAfter->key();   // 20261111 ZJH 这一行现在对着改名后的键
                m_pTplName->setText(pAfter->strTemplate);   // 20261111 ZJH 回到真名字（成了是新名、被拒是原名）
            }
            m_bTplRowSyncing = false;   // 20261111 ZJH 程序化改完：回发恢复
            if (bOk) { m_strRoiKey.clear(); applyTool(); }   // 20261111 ZJH 键变了：手柄按新键重挂
        });
    });
    // 20261111 ZJH 点勾：启用 / 停用；被拒（没权限）勾回弹
    connect(m_pTplOn, &QCheckBox::clicked, this, [this](bool bOn) {   // 20261111 ZJH 点勾：启用 / 停用这一份
        if (m_bTplRowSyncing || !m_pCtl || !m_pTplOn || !m_pTplOn->isVisible()) return;   // 20261111 ZJH 同步中 / 控件没了 / 不可见：不提交
        const TemplateEntry* pCur = m_pCtl->current();   // 20261111 ZJH 选中的条目
        if (!pCur || pCur->nTemplate < 0 || pCur->key() != m_strTplRowKey) return;   // 20261111 ZJH 这一行对着的不是选中的那一条：不提交
        if (!m_pCtl->setTemplateOn(bOn)) {   // 20261111 ZJH 被拒：勾回弹到真实状态
            const TemplateEntry* pAfter = m_pCtl->current();   // 20261111 ZJH 操作后选中的条目
            m_bTplRowSyncing = true;   // 20261111 ZJH 程序化改这一行：期间不回发
            m_pTplOn->setChecked(pAfter ? pAfter->bTemplateOn : !bOn);   // 20261111 ZJH 勾回弹到线上的真实状态
            m_bTplRowSyncing = false;   // 20261111 ZJH 程序化改完：回发恢复
        }
    });
    m_pExtrasPanel = new TemplateExtrasPanel(m_pSideHost);
    pHostL->addWidget(m_pExtrasPanel);
    m_pExtrasPanel->hide();   // 20261111 ZJH 先藏着：选中模板类条目才露（syncExtras）
    connect(m_pExtrasPanel, &TemplateExtrasPanel::exportRequested, this, [this] {
        if (m_pCtl && m_pCtl->extras()) m_pCtl->extras()->exportBundle();   // 20261111 ZJH 存模板包：不写方案
    });
    connect(m_pExtrasPanel, &TemplateExtrasPanel::importRequested, this, [this] {
        if (!m_pCtl || !m_pCtl->extras()) return;
        leaveLevelView();                  // 20261111 ZJH S3c（评审建议 2）：看层中先回平常的画面（装进来的图要画、手柄要挂；标准形状 / 自动建议入口早就这么做）
        endTouch();                        // 20261111 ZJH 装进来要换模型框 / 参考图：先收取样、手柄与掩模会话
        endRoiUi();
        endRegionSession();
        m_pCtl->extras()->importBundle();  // 20261111 ZJH 装模板包：一步可撤销
        m_strRoiKey.clear();               // 20261111 ZJH 手柄按装进来的模型框重挂
        applyTool();
    });
    connect(m_pExtrasPanel, &TemplateExtrasPanel::standardShapeRequested, this, [this] { onStandardShape(); });
    connect(m_pExtrasPanel, &TemplateExtrasPanel::levelChanged, this, [this](int nLevel) { onLevelChanged(nLevel); });
    // 20261111 ZJH S3 修（评审 S1 / S3）：展开 / 收起「更多」区：收起时退出看层并放掉参考图；展开时才读层次（右栏重建不再每次读模型文件）
    connect(m_pExtrasPanel, &TemplateExtrasPanel::expandedChanged, this, [this](bool) { syncExtras(); });
    pHostL->addWidget(m_pCavityBox, 1);                             // 20261111 ZJH 摆进右栏容器（多出来的高度归它：表格伸长，上面那份内容不被拉出大空白）
    m_pCavityBox->hide();                                           // 20261111 ZJH 先藏着：选中三个匹配之一才露（syncCavity）
    pRoot->addWidget(m_pSideScroll, 0);             // 20261031 ZJH 右栏不拉伸
    // 20261104 ZJH P3b：参数名一列的定宽——同整页右栏参数面板（六个字的参数名一行放得下；两边的编辑器一列对齐）
    m_nNameWidth = fontMetrics().horizontalAdvance(QStringLiteral("最小节距下限")) + uiTokens().nSpace1;   // i18n: skip（量宽：同 SideParamPanel 的参数名一列）

    // ---- 接线 ----
    // 20261031 ZJH 清单换了选中：收起图上编辑，选中新条目，按工具重挂
    connect(m_pTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* pItem) {
        if (m_bSyncing || !pItem || !m_pCtl) return;  // 20261031 ZJH 程序化改、空行或没有控制器：不理
        const QString strKey = pItem->data(0, Qt::UserRole).toString();  // 20261031 ZJH 条目键存在第一列
        if (strKey.isEmpty()) return;   // 20261011 ZJH 组标题行：不选
        endRoiUi();                     // 20261031 ZJH 收起模型框手柄
        endRegionSession();             // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->select(strKey);         // 20261031 ZJH 让控制器选中这一条
        applyTool();                    // 20261031 ZJH 按当前工具挂编辑
    });
    // 20261031 ZJH 点了工具按钮：编号就是工具，交控制器后按新工具进图上编辑
    connect(m_pToolGroup, &QButtonGroup::idClicked, this, [this](int nTool) {
        if (!m_pCtl) return;                // 20261031 ZJH 没有控制器：不理
        m_pCtl->endTestView();              // 20261110 ZJH 「测试」之后只画着结果：点工具按钮回到调框
        m_pCtl->setTool(static_cast<TplTool>(nTool));  // 20261031 ZJH 记下工具
        applyTool();                        // 20261031 ZJH 按新工具进 / 出图上编辑
    });
    // 20261021 ZJH Q16b-P3：取样开关——按下开取样；弹起收取样并把模型框手柄挂回去
    connect(m_pBtnTouch, &QPushButton::clicked, this, [this](bool bOn) {
        if (bOn) {   // 20261021 ZJH 按下：开
            startTouch();  // 20261031 ZJH 开取样
            return;        // 20261031 ZJH 开了就完事
        }
        endTouch();   // 20261021 ZJH 弹起：收
        applyTool();  // 20261031 ZJH 手柄按当前工具挂回去
    });
    // 20261021 ZJH Esc（只在取样时启用）：同弹起
    connect(m_pTouchEsc, &QShortcut::activated, this, [this] {
        endTouch();  // 20261031 ZJH 收取样
        applyTool();  // 20261031 ZJH 手柄按当前工具挂回去
    });
    // 20261031 ZJH 「重新框」：收掉别的编辑，工具切到模型框，让视图进拖框态
    connect(m_pBtnRedraw, &QPushButton::clicked, this, [this] {
        if (!m_pCtl || !m_pCtl->current()) return;  // 20261031 ZJH 没控制器或没选中：不理
        endTouch();   // 20261021 ZJH Q16b-P3：重新框与取样互斥
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        endRoiUi();          // 20261031 ZJH 收起模型框手柄
        m_pCtl->endTestView();                          // 20261110 ZJH 「测试」之后只画着结果：重新框回到调框
        if (m_pCtl->tool() == TplTool::Search) {        // 20261106 ZJH 现场简化 P1c：搜索框工具下「重新框」= 重拖一个搜索框（松手马上生效）
            m_pStrip->view()->beginRoiDraw(QStringLiteral("rect1"));
            m_strRoiKey = m_pCtl->current()->key() + QStringLiteral("#sdraw");
            return;
        }
        m_pCtl->setTool(TplTool::Box);                  // 20261031 ZJH 工具切到模型框
        m_pStrip->view()->beginRoiDraw(roiShapeOf());   // 20261011 ZJH 松手发 roiDrawn
        // 20261031 ZJH 记成画框态（键带「#draw」后缀）
        m_strRoiKey = m_pCtl->current()->key() + QStringLiteral("#draw");
    });
    // 20261031 ZJH 换图像来源：收掉区域会话，交控制器取图，手柄重挂
    connect(m_pSource, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl) return;  // 20261031 ZJH 程序化改或没有控制器：不理
        leaveLevelView();                   // 20261111 ZJH S3 修（评审 S1）：看着金字塔层时换来源——先回平常的画面（不然换了图画面还是参考图，易困惑）
        endRegionSession();                 // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->setImageSource(static_cast<TplImageSource>(nIndex));  // 20261031 ZJH 下标就是来源
        m_strRoiKey.clear();                // 20261031 ZJH 手柄按新图重挂
        applyTool();                        // 20261031 ZJH 按当前工具挂编辑
    });
    // 20261101 ZJH P1-2：「从文件打开…」/「上一张」/「下一张」——同换来源：收掉区域会话，交控制器换图，手柄按新图重挂
    const auto fnSwitchImage = [this](const std::function<bool(TemplatePageController*)>& fnDo) {
        if (!m_pCtl) return;                // 20261101 ZJH 没有控制器：不理
        leaveLevelView();                   // 20261111 ZJH S3 修（评审 S1）：看层时翻图 / 换图——先回平常的画面
        endRegionSession();                 // 20261101 ZJH 收掉区域会话（不提交；同换来源下拉）
        fnDo(m_pCtl);                       // 20261101 ZJH 换图（取消 / 翻不了时图不变，下面照样把编辑按原样挂回去）
        m_strRoiKey.clear();                // 20261101 ZJH 手柄按眼前的图重挂
        applyTool();                        // 20261101 ZJH 按当前工具挂编辑
    };
    // 20261101 ZJH 「从文件打开…」：控制器经钩子弹文件框
    connect(m_pBtnOpenFile, &QPushButton::clicked, this, [fnSwitchImage] { fnSwitchImage([](TemplatePageController* p) { return p->openImageFile(); }); });
    // 20261101 ZJH 「上一张」
    connect(m_pBtnPrevImage, &QPushButton::clicked, this, [fnSwitchImage] { fnSwitchImage([](TemplatePageController* p) { return p->stepImage(-1); }); });
    // 20261101 ZJH 「下一张」
    connect(m_pBtnNextImage, &QPushButton::clicked, this, [fnSwitchImage] { fnSwitchImage([](TemplatePageController* p) { return p->stepImage(1); }); });
    // 20261031 ZJH 「训练」
    // 20261106 ZJH 现场简化 P4「测试」：不能测说原因（能测时结果由控制器在提示行说）
    // 20261110 ZJH 曲线上拖阈值线松手：写这个工具的阈值（改了就生效、进撤销栈、重评——同右栏那一格）
    connect(m_pStrip, &PreviewStrip::profileThresholdChanged, this, [this](double dThreshold) {
        const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;
        if (pE && pE->eKind == TrainKind::Locator && m_pCtl->onlineModel().contains(QStringLiteral("threshold"))) {
            m_pCtl->setLive(QStringLiteral("threshold"), dThreshold);
        }
    });
    connect(m_pBtnTest, &QPushButton::clicked, this, [this] {
        endTouch();   // 20261106 ZJH 先收取样（同训练）
        QString strWhy;
        if (m_pCtl->testOnce(&strWhy)) return;   // 20261106 ZJH 开始了：结果由控制器经 message 说
        m_pHint->setText(strWhy);               // 20261106 ZJH 不能测：提示行说原因
        m_pHint->setProperty("level", 2);       // 20261106 ZJH 警告色
        emit pageMessage(strWhy, 2);            // 20261106 ZJH 转给宿主（底栏）
    });
    connect(m_pBtnTrain, &QPushButton::clicked, this, [this] {
        endTouch();   // 20261021 ZJH Q16b 评审 A-9：开训练先收取样（训练期间不该还按着「取样」）
        // 20261111 ZJH S3 修（评审 I9）：「工作台工位 ≠ 模板页条目工位就不训」的闸已下沉到控制器的训练入口（train()），这里直接交给它
        if (m_pCtl) m_pCtl->train();  // 20261031 ZJH 交控制器训练（拒绝时它在提示里说原因）
    });
    // 20261031 ZJH 「放弃改动」：草稿丢掉，手柄与图回到线上那份
    connect(m_pBtnDiscard, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;   // 20261031 ZJH 没有控制器：不理
        endRegionSession();    // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->discardDraft();  // 20261031 ZJH 丢掉这一条的草稿
        m_strRoiKey.clear();   // 20261011 ZJH 手柄回到线上那个框
        applyTool();           // 20261031 ZJH 按当前工具挂编辑
        showImage();           // 20261031 ZJH 图与叠加按线上那份重画
    });
    // 20261031 ZJH 「停止」：停掉这次训练（还在写候选就作废写入，排着或在跑的回测按停止收尾）
    connect(m_pBtnStop, &QPushButton::clicked, this, [this] {
        if (m_pCtl) m_pCtl->stop();  // 20261031 ZJH 交控制器停
    });
    // 20261031 ZJH 「新增模板」：收起图上编辑，控制器新增一份并选中它
    connect(m_pBtnAdd, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;         // 20261031 ZJH 没有控制器：不理
        endRoiUi();                  // 20261031 ZJH 收起模型框手柄
        endRegionSession();          // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->addTemplate();       // 20261031 ZJH 新增一份停用的空模板并选中
        applyTool();                 // 20261031 ZJH 按当前工具挂编辑
    });
    // 20261031 ZJH 「删除模板」：第一下只进待确认，3 秒内同一条再点才删
    connect(m_pBtnRemove, &QPushButton::clicked, this, [this] {
        if (!m_pCtl || !m_pCtl->current()) return;  // 20261031 ZJH 没控制器或没选中：不理
        // 20261011 ZJH Q2c 评审 F22：删的是线上模板（产线当场少一份），同项目其它就地的破坏性动作——第一下只提示，3 秒内再点才删
        const QString strKey = m_pCtl->current()->key();
        if (m_strRemoveArmedKey != strKey) {                 // 20261031 ZJH 不是待确认的那一条：这一下只进待确认
            m_strRemoveArmedKey = strKey;                    // 20261031 ZJH 记下待确认的条目
            m_pBtnRemove->setText(tr("再点一次删除"));             // 20261031 ZJH 按钮字改成再点一次
            setButtonTone(m_pBtnRemove, ButtonTone::Stop);   // 20261028 ZJH P3-e：待确认——红实心白字（再点就删），与平时的红描边分得开
            const int nGen = ++m_nRemoveArmGen;              // 20261031 ZJH 新代号（3 秒后只撤自己这一次）
            // 20261031 ZJH 3 秒后：代号没变就撤掉待确认
            QTimer::singleShot(3000, this, [this, nGen] {
                if (nGen == m_nRemoveArmGen) disarmRemove();   // 20261011 ZJH 只撤自己那一次
            });
            return;  // 20261031 ZJH 这一下不删
        }
        disarmRemove();  // 20261031 ZJH 第二下：先撤掉待确认样式
        endRoiUi();      // 20261031 ZJH 收起模型框手柄
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->removeTemplate();  // 20261031 ZJH 删掉选中的这一份
        applyTool();               // 20261031 ZJH 按当前工具挂编辑
    });
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    pView->setBrushClickDot(true);         // 20261104 ZJH P5-6 评审 1：涂掩模的画笔单击也落一点（同 VisionPro）
    // 20261104 ZJH P5-6 评审 1：画笔这一笔被视图取消（点太少）——下一拍重装画笔，不然左键从此没反应
    connect(pView, &HalconView::roiEditCancelled, this, [this] {
        QTimer::singleShot(0, this, [this] {
            HalconView* pV = m_pStrip->view();   // 20261104 ZJH 本页的大图视图
            if (m_bPainting && m_eMaskMode == MaskMode::Brush && !pV->roiEditing() && !pV->stamping()) armMaskPaint();
        });
    });
    // 20261031 ZJH 拖框松手：新框进草稿，接着挂手柄
    connect(pView, &HalconView::roiDrawn, this, [this](const QVariantMap& roi) {
        if (!m_pCtl) return;       // 20261031 ZJH 没有控制器：不理
        if (m_bPainting) {         // 20261104 ZJH P5-6 在涂掩模：拖出 / 点出的形状按颜色涂上（选区：记下）
            onMaskShapeDrawn(roi);
            return;
        }
        if (m_pCtl->tool() == TplTool::Search) {   // 20261106 ZJH 现场简化 P1c：拖出搜索框——马上生效（不进草稿），接着挂手柄
            m_pCtl->setSearchBox(roi);
            m_strRoiKey.clear();
            applyTool();
            return;
        }
        m_pCtl->onRoiDrawn(roi);   // 20261011 ZJH 新框进草稿
        m_strRoiKey.clear();       // 20261031 ZJH 手柄要重挂
        applyTool();               // 20261011 ZJH 接着挂手柄，可以再微调
    });
    // 20261031 ZJH 手柄改动：停住或松手、且手柄挂在选中条目上才进草稿
    connect(pView, &HalconView::roiLiveChanged, this, [this](const QVariantMap& roi, bool bSettled) {
        if (!m_pCtl || !bSettled) return;                              // 20261031 ZJH 没控制器、还在拖：不理
        if (m_bPainting) {                                             // 20261104 ZJH P5-6 在涂掩模：是最近一笔 / 选区的手柄停住了
            adjustMaskLastShape(roi);
            return;
        }
        const TemplateEntry* pE = m_pCtl->current();                   // 20261031 ZJH 选中的条目
        // 20261106 ZJH 现场简化 P1c：搜索框的手柄停住 / 松手——马上生效（手柄挂着的还得是这一条的搜索框）
        if (m_pCtl->tool() == TplTool::Search) {
            if (pE && m_strRoiKey == pE->key() + QStringLiteral("#search")) m_pCtl->setSearchBox(roi);
            return;
        }
        // 20261011 ZJH 停住 / 松手：进草稿（20261105 ZJH P6 评审 2：几何定位还要手柄挂着的就是此刻要改的框）
        if (pE && m_strRoiKey == pE->key() && m_strRoiHung == m_pCtl->locatorRoi()) m_pCtl->onRoiDrawn(roi);
    });
    connect(pView, &HalconView::roiEdited, this, &TemplatePage::onRoiEdited);  // 20261031 ZJH 视图交回一笔图形：交区域会话处理
    // 20261021 ZJH Q16b-P3：视图的取样信号（只在本页开了取样时有）
    connect(pView, &HalconView::touchHover, this, &TemplatePage::onTouchHover);
    // 20261031 ZJH 光标离开大图
    connect(pView, &HalconView::touchHoverLeft, this, [this] {
        if (m_bTouch) m_pStrip->view()->setTouchPreview({}, HalconView::TouchShade::None);   // 光标离开大图：预览清掉
    });
    connect(pView, &HalconView::touchClicked, this, &TemplatePage::onTouchClicked);          // 20261031 ZJH 单击：建议进草稿
    // 20261031 ZJH 图上单击：原点工具设原点，擦边工具擦掉点中的那段轮廓
    connect(pView, &HalconView::pixelClicked, this, [this](double dRow, double dCol) {
        // 20261031 ZJH 原点工具且不在会话里：交控制器设原点
        if (m_pCtl && m_pCtl->tool() == TplTool::Origin && !m_bPainting) m_pCtl->onOriginClicked(dRow, dCol);
        // 20261026 ZJH P2-t5：擦边——点中半径按缩放换成图像像素（屏幕上 12 px）
        if (m_pCtl && m_pCtl->tool() == TplTool::Erase && !m_bPainting)
            if (m_pCtl->eraseContourAt(dRow, dCol, kErasePickRadius / std::max(0.05, m_pStrip->view()->currentZoom()))) showImage();   // 20261026 ZJH 评审：擦完掩模当场画上
    });
    // 20261104 ZJH P5-6 粘贴落点：块的左上角放在单击处（原来的「新图形 → 加入 → 完成」编辑条接线撤了：每一笔直接进草稿）
    connect(pView, &HalconView::stampPlaced, this, &TemplatePage::onMaskStampPlaced);
    rebuildSide();  // 20261031 ZJH 右栏先建一份（没选中时是空状态）
}

// ---------------------------------------------------------------- 对外

// 20261031 ZJH 页面露面：重列清单，没选中就选第一条，再按工具挂编辑、画图
void TemplatePage::activate() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不动
    m_pCtl->refresh();    // 20261031 ZJH 重列清单（方案可能变过）
    // 20261031 ZJH 没选中且清单不空：选第一条
    if (!m_pCtl->current() && !m_pCtl->entries().vecEntries.isEmpty()) m_pCtl->select(m_pCtl->entries().vecEntries.first().key());
    m_strRoiKey.clear();  // 20261031 ZJH 手柄按选中重挂
    applyTool();          // 20261031 ZJH 按当前工具进图上编辑
    showImage();          // 20261031 ZJH 画图与叠加
}

// 20261031 ZJH 统一入口：选中这个节点的条目并按下对应工具，找不到交回假
bool TemplatePage::focusEntry(const QString& strStation, const QString& strNode, TplTool eTool) {
    if (eTool == TplTool::Mask) m_eMaskColor = MaskColor::DontCare;   // 20261104 ZJH P5-6 评审 5：「编辑掩模」= 涂不关注（负区域那条路在 beginRegionSession 里选黄）
    if (!m_pCtl) return false;  // 20261031 ZJH 没有控制器：做不了
    endRoiUi();                 // 20261031 ZJH 收起模型框手柄
    endRegionSession();         // 20261031 ZJH 收掉区域会话（不提交）
    if (!m_pCtl->selectNode(strStation, strNode)) return false;  // 20261031 ZJH 清单里没有这个节点：交回假
    m_pCtl->setTool(eTool);     // 20261031 ZJH 按下对应工具
    m_strRoiKey.clear();        // 20261031 ZJH 手柄按新选中重挂
    applyTool();                // 20261031 ZJH 按工具进图上编辑
    showImage();                // 20261031 ZJH 画图与叠加
    return true;                // 20261031 ZJH 选中了
}

// 20261106 ZJH 现场简化 P3：位置条（见头文件）。条目集合变了才重建按钮（点按钮换位置时集合不变，按钮不会在自己的 clicked 里被删）
void TemplatePage::syncPosStrip() {
    if (!m_pPosStrip || !m_pCtl) return;
    const QVector<TemplateEntry> vec = m_pCtl->groupEntries();   // 20261106 ZJH 同组的全部位置（空 = 不是装配的位置）
    QStringList lstKeys;                                         // 20261106 ZJH 此刻该摆的键
    for (const TemplateEntry& e : vec) lstKeys << e.key();
    if (lstKeys != m_lstPosKeys) {                               // 20261106 ZJH 集合变了：重建
        for (QPushButton* p : m_vecPosBtns) p->deleteLater();    // 20261106 ZJH 旧按钮下一拍删（同一调用栈里可能还在用）
        m_vecPosBtns.clear();
        m_lstPosKeys = lstKeys;
        auto* pLay = qobject_cast<QHBoxLayout*>(m_pPosStrip->layout());
        for (const TemplateEntry& e : vec) {
            auto* pBtn = new QPushButton(m_pPosStrip);           // 20261106 ZJH 一个位置一颗
            pBtn->setCheckable(true);
            pBtn->setObjectName(QStringLiteral("tplPos:") + e.key());   // 20261106 ZJH 用例按名字找
            const QString strKey = e.key();                      // 20261106 ZJH 点了换到它
            connect(pBtn, &QPushButton::clicked, this, [this, strKey] { pickPosition(strKey); });
            if (pLay) pLay->insertWidget(pLay->count() - 1, pBtn);   // 20261106 ZJH 插在弹簧前
            m_vecPosBtns.push_back(pBtn);
        }
    }
    const TemplateEntry* pCur = m_pCtl->current();               // 20261106 ZJH 选中的那条
    for (qsizetype i = 0; i < vec.size() && i < m_vecPosBtns.size(); ++i) {
        const TemplateEntry& e = vec.at(i);
        QPushButton* pBtn = m_vecPosBtns.at(i);
        QString strName = e.strLabel.section(QStringLiteral(" · "), 0, 0);   // 20261106 ZJH 位置名（「目标1 · 目标 · 点1」取头一段）
        if (strName.isEmpty() || strName == tr("卡槽")) strName = e.strLabel;   // 20261106 ZJH 卡槽写全
        const bool bTrained = m_pCtl->entryTrained(e);           // 20261106 ZJH 训没训
        pBtn->setText(bTrained ? strName : tr("%1 · 没训练").arg(strName));
        pBtn->setToolTip(e.strLabel);
        const QSignalBlocker blk(pBtn);                          // 20261106 ZJH 程序化改勾选不发信号
        pBtn->setChecked(pCur && pCur->key() == e.key());
        pBtn->setEnabled(!m_pCtl->busy());                       // 20261106 ZJH 训练中不换
    }
    m_pPosStrip->setVisible(m_bPosNav && !vec.isEmpty());   // 20261106 ZJH 关着按位置切换（六步页卡片打开）时不露
}

// 20261106 ZJH 现场简化 P3：按位置切换开不开（见头文件）
void TemplatePage::setPositionNavEnabled(bool bOn) {
    if (m_bPosNav == bOn) return;
    m_bPosNav = bOn;
    syncPosStrip();   // 20261106 ZJH 位置条跟着露 / 藏
}

// 20261106 ZJH 现场简化 P3：换到组里这一条（见头文件）
void TemplatePage::pickPosition(const QString& strKey) {
    if (!m_pCtl) return;
    for (const TemplateEntry& e : m_pCtl->groupEntries()) {
        if (e.key() != strKey) continue;
        // 20261106 ZJH 接了宿主：请宿主换（就地做时编辑区跟着换，训练前那道工位校验才对得上）；没接：自己选中
        if (isSignalConnected(QMetaMethod::fromSignal(&TemplatePage::positionPicked))) {
            emit positionPicked(e.strStation, e.strNode);
        } else {
            focusEntry(e.strStation, e.strNode, TplTool::Box);
        }
        return;
    }
}

// 20261031 ZJH 用例读：中栏状态行此刻的字
QString TemplatePage::statusShown() const { return m_pStatus->text(); }
// 20261106 ZJH 用例读：提示行此刻的字
QString TemplatePage::hintShown() const { return m_pHint->text(); }
// 20261031 ZJH 用例读：中栏图的来历此刻的字
QString TemplatePage::imageShown() const { return m_pImageCaption->chipText(); }

// 20261031 ZJH 用例读：右栏标题，右栏还没建时为空
QString TemplatePage::sideTitle() const { return m_pSideTitle ? m_pSideTitle->text() : QString(); }

// 20261031 ZJH 用例读：某个查找期参数的编辑器，没有或已删交回空
QWidget* TemplatePage::liveEditor(const QString& strKey) const { return m_mapLiveEditors.value(strKey).data(); }

// 20261031 ZJH 清单与右栏推到下一轮事件循环重建，同一轮里多次只排一次
void TemplatePage::scheduleRefresh() {
    if (m_bRefreshQueued) return;   // 20261011 ZJH 已排上：这一轮里多次 changed 合并成一次
    m_bRefreshQueued = true;        // 20261031 ZJH 记下已排上
    // 20261031 ZJH 零延时定时器：回到事件循环再做（不在控件自己的信号里删它）
    QTimer::singleShot(0, this, [this] {
        m_bRefreshQueued = false;   // 20261031 ZJH 先清标记，重建期间再来的变动可以再排
        rebuildList();              // 20261031 ZJH 重建清单（签名不变就不动）
        rebuildSide();              // 20261031 ZJH 重建右栏（结构不变只刷值）
    });
}

// 20261111 ZJH S2：穴位区推到下一轮同步（合并多次变化）——会话的 changed 可能正是穴位部件自己的信号（改格子 → 写回 → changed），
// 当场重摆它的表格 = 在控件自己的信号里删它的格子
void TemplatePage::scheduleCavitySync() {
    if (m_bCavitySyncQueued) return;   // 20261111 ZJH 已排上：这一轮里多次 changed 合并成一次
    m_bCavitySyncQueued = true;        // 20261111 ZJH 记下已排上
    QTimer::singleShot(0, this, [this] {
        m_bCavitySyncQueued = false;   // 20261111 ZJH 先清标记
        syncCavity();                  // 20261111 ZJH 同步穴位区
    });
}

// 20261111 ZJH S2：穴位区按选中条目露 / 藏并喂内容：只三个匹配（规格里有 cavities）露；生产精简态（现场改模板只留模型框）不露。
// 内容、忙态（会话在跑 / 模板在训练）、结果行都从会话读；大图上的核对叠加变了才重画
void TemplatePage::syncCavity() {
    if (!m_pCtl || !m_pCavityBox || !m_pCavityPage || !m_pCavityToggle) return;   // 20261111 ZJH 没有控制器 / 还没建好 / 宿主先销毁了
    CavitySession* pCav = m_pCtl->cavity();   // 20261111 ZJH 穴位会话
    const bool bShow = pCav && pCav->capable() && !m_bProduction;   // 20261111 ZJH 露不露
    m_pCavityBox->setVisible(bShow);          // 20261111 ZJH 露 / 藏整块
    if (!bShow) {   // 20261111 ZJH 藏着：部件也喂空（换方案 / 选中清掉后表格与结果行跟着清，再露出来不带旧内容）
        m_strCavityNode.clear();
        m_pCavityPage->setView(CavityView{});
        m_pCavityPage->setMessage(QString(), false);
        return;
    }
    const TemplateEntry* pE = m_pCtl->current();   // 20261111 ZJH 选中的条目（capable 为真必有）
    m_strCavityNode = pE ? pE->strStation + QLatin1Char('/') + pE->strNode : QString();   // 20261111 ZJH 开关点的是它
    const CavityView view = pCav->view();   // 20261111 ZJH 部件要显示的内容
    m_pCavityPage->setView(view);           // 20261111 ZJH 喂内容（列表没变不重摆表格、容差没变不碰输入框）
    m_pCavityPage->setBusy(pCav->busy() || m_pCtl->busy());   // 20261111 ZJH 写类作业在跑 / 模板在训练：按钮灰着（评估在途不灰）
    m_pCavityPage->setMessage(pCav->message(), pCav->messageIsError());   // 20261111 ZJH 最近一次动作的结果
    // 20261111 ZJH 开关上带穴数；还没示教说「还没示教」
    m_pCavityToggle->setText(view.vecCavities.isEmpty() ? tr("穴位（还没示教）") : tr("穴位 · %1 个").arg(view.vecCavities.size()));
    // 20261111 ZJH 展开与否：用户点过的按记的；没点过的有穴位展开、没穴位收起
    const bool bOpen = m_mapCavityOpen.value(m_strCavityNode, !view.vecCavities.isEmpty());
    m_pCavityPage->setVisible(bOpen);   // 20261111 ZJH 部件随之露 / 藏
    m_pCavityToggle->setIcon(themedIcon(QString::fromLatin1(bOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261111 ZJH 箭头
}

// 20261031 ZJH 右栏结构没变时：把查找期参数编辑器原地刷成当前值，可用性跟上
void TemplatePage::syncLiveEditors() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不刷
    const QVariantMap live = m_pCtl->liveParams();  // 20261031 ZJH 查找期键当前值
    const bool bBusy = m_pCtl->busy();              // 20261031 ZJH 忙时编辑器灰
    // 20261031 ZJH 逐个编辑器刷
    for (auto it = m_mapLiveEditors.cbegin(); it != m_mapLiveEditors.cend(); ++it) {
        QWidget* w = it.value().data();                    // 20261031 ZJH 编辑器（可能已被删）
        if (!w) continue;              // 20261031 ZJH 已删的跳过
        const QString strFlag = tplAutoFlagOf(it.key());   // 20261026 ZJH 评审 I1：勾着自动的那几行一直灰着（值由训练按实拍定）
        w->setEnabled(!bBusy && (strFlag.isEmpty() || !m_pCtl->liveAuto(strFlag)));  // 20261031 ZJH 不忙、且没勾自动才可改
        if (w->hasFocus()) continue;   // 20261011 ZJH 正在敲的不动（不把用户半截的输入冲掉）
        const QVariant v = live.value(it.key());           // 20261031 ZJH 这个键的当前值
        const QSignalBlocker block(w);   // 20261011 ZJH 程序化刷新不当成用户改
        if (auto* pD = qobject_cast<QDoubleSpinBox*>(w)) {  // 20261031 ZJH 小数框
            pD->setValue(v.toDouble());                     // 20261031 ZJH 填小数
        } else if (auto* pI = qobject_cast<QSpinBox*>(w)) {  // 20261031 ZJH 整数框
            pI->setValue(v.toInt());                        // 20261031 ZJH 填整数
        } else if (auto* pC = qobject_cast<QCheckBox*>(w)) {  // 20261031 ZJH 勾选框
            pC->setChecked(v.toBool());                     // 20261031 ZJH 勾上布尔值
        } else if (auto* pCb = qobject_cast<QComboBox*>(w)) {  // 20261031 ZJH 下拉
            pCb->setCurrentIndex(std::max(0, pCb->findData(v)));  // 20261031 ZJH 选中值对应的项，找不到选第一项
        }
    }
    syncNumMatchesHint();   // 20261111 ZJH 查找个数 / 逐个检测变了（本页改、撤销 / 重做、下面参数面板改）：提示行跟着显隐
}

// 20261111 ZJH 「查找个数」下面那行提示按此刻的个数与逐个检测开关显隐（没有这一行 = 不动）
void TemplatePage::syncNumMatchesHint() {
    if (!m_pCtl || !m_pNumMatchesRow) return;   // 20261111 ZJH 没有控制器 / 这一份右栏没有提示行
    m_pNumMatchesRow->setVisible(m_pCtl->numMatchesHintDue());   // 20261111 ZJH 个数 ≠ 1 且逐个检测没开才露
}

// 20261031 ZJH 「删除模板」撤掉待确认：字与样式回到平时，作废还在等的 3 秒定时器
void TemplatePage::disarmRemove() {
    m_strRemoveArmedKey.clear();  // 20261031 ZJH 没有待确认的条目了
    ++m_nRemoveArmGen;            // 20261031 ZJH 代号加一：排着的 3 秒定时器到点不再动作
    if (m_pBtnRemove) m_pBtnRemove->setText(tr("删除模板"));                 // 20261031 ZJH 按钮字改回「删除模板」
    if (m_pBtnRemove) setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e：撤了待确认，回平时的红描边
}

// 20261031 ZJH 用例读：右栏全部标签的字，一个一行
QString TemplatePage::sideText() const {
    QStringList lst;   // 20261011 ZJH 右栏里所有标签的字（按出现顺序）
    if (m_pSide) {     // 20261031 ZJH 右栏建过才读
        // 20261031 ZJH 逐个标签取字（20261104 ZJH P3b：参数名放不下会省略——有全名的取全名）
        for (const QLabel* p : m_pSide->findChildren<QLabel*>()) {
            const QVariant varFull = p->property("fullName");   // 20261104 ZJH 参数名的全名（别的标签没有）
            lst << (varFull.isValid() ? varFull.toString() : p->text());   // 20261104 ZJH 有全名取全名
        }
    }
    return lst.join(QLatin1Char('\n'));  // 20261031 ZJH 按换行连起来
}

// ---------------------------------------------------------------- 刷新

// 20261031 ZJH 重建左栏清单：签名不变不动，变了整份重列并选回选中项
void TemplatePage::rebuildList() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不建
    const TemplateEntryList& lst = m_pCtl->entries();  // 20261102 ZJH 清单（条目）
    const TemplateEntry* pCur = m_pCtl->current();     // 20261031 ZJH 选中的条目
    QStringList lstSig;   // 20261102 ZJH 签名：组、键、字、状态字、选中
    // 20261031 ZJH 每个条目拼一段：组键、键、显示文字、状态字
    // 20261111 ZJH S3：多模板里停用的那份在名字后面标「（停用）」（签名也带上：勾 / 撤销后清单当场跟上）
    const auto fnLabelOf = [this](const TemplateEntry& e) { return (e.nTemplate >= 0 && !e.bTemplateOn) ? e.strLabel + tr("（停用）") : e.strLabel; };
    for (const TemplateEntry& e : lst.vecEntries) lstSig << e.strGroupKey + QLatin1Char('|') + e.key() + QLatin1Char('|') + fnLabelOf(e) + QLatin1Char('|') + m_pCtl->pillOf(e.key());
    lstSig << (pCur ? pCur->key() : QString());   // 20261102 ZJH 再拼选中的键
    const QString strSig = lstSig.join(QLatin1Char('\n'));  // 20261031 ZJH 各段按换行连成签名
    if (strSig == m_strListSig) return;                     // 20261031 ZJH 签名没变：不重建
    m_strListSig = strSig;  // 20261031 ZJH 记下新签名
    m_bSyncing = true;      // 20261031 ZJH 程序化改控件期间不回发（接线里看这个标志）
    {
        const QSignalBlocker block(m_pTree);  // 20261031 ZJH 重列期间清单不发选中变化
        m_pTree->clear();                     // 20261031 ZJH 清掉旧行
        QTreeWidgetItem* pGroup = nullptr;    // 20261031 ZJH 当前组标题行
        QString strGroupKey;                  // 20261031 ZJH 当前组的键
        QTreeWidgetItem* pSel = nullptr;      // 20261031 ZJH 要选回的那一行
        // 20261031 ZJH 逐条目建行，换组时先插一行组标题
        for (const TemplateEntry& e : lst.vecEntries) {
            if (!pGroup || e.strGroupKey != strGroupKey) {   // 20261011 ZJH 换组：一行组标题（不可选）
                pGroup = new QTreeWidgetItem(m_pTree, QStringList{e.strGroup});  // 20261031 ZJH 组标题行
                pGroup->setFlags(Qt::ItemIsEnabled);         // 20261031 ZJH 只可用、不可选
                QFont f = pGroup->font(0);                   // 20261031 ZJH 取标题行的字体
                f.setBold(true);  // 20261031 ZJH 组标题用粗体，和下面的条目行分开
                pGroup->setFont(0, f);                       // 20261031 ZJH 粗体字体设回标题行第一列
                pGroup->setFirstColumnSpanned(true);         // 20261031 ZJH 标题跨两列
                strGroupKey = e.strGroupKey;                 // 20261031 ZJH 记下当前组键
            }
            auto* pItem = new QTreeWidgetItem(pGroup, QStringList{fnLabelOf(e), m_pCtl->pillOf(e.key())});  // 20261031 ZJH 条目行：名字 | 状态字，挂在组标题下（20261111 ZJH S3：停用的标「（停用）」）
            pItem->setData(0, Qt::UserRole, e.key());        // 20261031 ZJH 键存在第一列（选中时取它）
            pItem->setToolTip(0, e.strLabel);                // 20261031 ZJH 悬停看全名（名字列可能被截）
            if (pCur && e.key() == pCur->key()) pSel = pItem;  // 20261031 ZJH 正是选中的那条：记下
        }
        m_pTree->expandAll();  // 20261031 ZJH 全部展开
        if (pSel) m_pTree->setCurrentItem(pSel);               // 20261031 ZJH 选回选中项（信号已屏蔽）
    }
    m_bSyncing = false;  // 20261031 ZJH 程序化改完
}

// 20261031 ZJH 中栏按钮与状态行：只改属性、不删控件，按选中条目、忙闲、草稿现算
void TemplatePage::syncCenter() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不动
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    const bool bModel = pE && pE->eKind == TrainKind::Template;   // 20261102 ZJH 只有模板类有图上工具与训练
    const bool bLoc = pE && pE->eKind == TrainKind::Locator;      // 20261105 ZJH P6-2 几何定位：只有搜索框，不训练
    const bool bBusy = m_pCtl->busy();            // 20261031 ZJH 训练 / 回测进行中
    const TrainKeys keys = m_pCtl->currentKeys();  // 20261031 ZJH 选中条目的键集（掩模、负区域、原点有没有）
    m_bSyncing = true;  // 20261031 ZJH 程序化改控件期间不回发
    // 20261105 ZJH P6-2 几何定位：掩模 / 原点 / 擦边 / 取样 / 训练 / 放弃改动都不露；框按钮叫「搜索框」；卡标题「调定位」
    // 20261105 ZJH 掩模 / 原点 / 擦边另受精简态管（精简态也藏）
    for (QWidget* w : std::initializer_list<QWidget*>{m_pBtnMask, m_pBtnOrigin, m_pBtnErase}) w->setVisible(!bLoc && !m_bProduction);
    for (QWidget* w : std::initializer_list<QWidget*>{m_pBtnTouch, m_pBtnTrain, m_pBtnDiscard}) w->setVisible(!bLoc);
    m_pBtnBox->setText(bLoc ? tr("搜索框") : tr("模型框"));
    m_pBtnBox->setToolTip(bLoc ? tr("拖手柄改搜索框：改了就生效，找到的画在图上") : tr("拖手柄改模型框；改了要训练，回测通过才生效"));
    m_pBtnRedraw->setToolTip(bLoc ? tr("在图上按住拖出一个新的搜索框") : tr("在图上按住拖出一个新的模型框"));
    if (m_pDrawTitle) m_pDrawTitle->setText(bLoc ? tr("调定位") : tr("画模板"));
    if (m_pDrawHint) m_pDrawHint->setText(bLoc ? tr("拖搜索框、改右边参数，改了就生效") : tr("在图上画；画好点「训练」"));
    if (m_pDrawHint) m_pDrawHint->setToolTip(tr("滚轮缩放；框外空白处按住左键拖动平移图像；画框、涂掩模时用右键或中键拖动平移"));   // 20261111 ZJH 用户 11-11「不能拖动图像」：悬停说清怎么挪图
    {
        const QStringList lstRois = m_pCtl->locatorRois();   // 20261105 ZJH 露着的框
        QStringList lstHave;                                 // 20261105 ZJH 下拉里此刻的项
        for (int i = 0; i < m_pLocRoi->count(); ++i) lstHave << m_pLocRoi->itemData(i).toString();
        if (lstHave != lstRois) {                            // 20261105 ZJH 框变了才重填
            const QSignalBlocker blk(m_pLocRoi);
            m_pLocRoi->clear();
            for (const QString& strKey : lstRois) m_pLocRoi->addItem(m_pCtl->specLabel(strKey), strKey);   // 20261105 ZJH 名字取规格（「框 1」「框 2」）
        }
        const QSignalBlocker blk(m_pLocRoi);
        m_pLocRoi->setCurrentIndex(std::max(0, m_pLocRoi->findData(m_pCtl->locatorRoi())));   // 20261105 ZJH 对上正在改的框
        m_pLocRoi->setVisible(bLoc && lstRois.size() > 1);  // 20261105 ZJH 不止一个框才露
        m_pLocRoi->setEnabled(!bBusy);
    }
    // 20261031 ZJH 当前工具那颗按钮按下
    if (QAbstractButton* p = m_pToolGroup->button(static_cast<int>(m_pCtl->tool()))) p->setChecked(true);
    // 20261109 ZJH 对位 Mark 工具链：几何运算 / Mark 取数没有框（只看结果）——框的两颗灰着
    const bool bLocBox = bLoc && !m_pCtl->locatorRois().isEmpty();
    m_pBtnBox->setEnabled((bModel || bLocBox) && !bBusy);    // 20261031 ZJH 能编辑且不忙才可改模型框（20261105 ZJH P6-2 几何定位改搜索框）
    m_pBtnRedraw->setEnabled((bModel || bLocBox) && !bBusy); // 20261031 ZJH 重新框同上
    const bool bTouchable = touchable();                  // 20261021 ZJH Q16b-P3：匹配条目、模型框工具、有图不忙才可点
    m_pBtnTouch->setEnabled(m_bTouch || bTouchable);      // 20261031 ZJH 开着时一直可点（好弹起），否则看能不能取样
    // 20261021 ZJH Q16b 评审 B-11：灰着时提示说为什么（同编辑器的取样按钮）
    m_pBtnTouch->setToolTip(m_bTouch || bTouchable
                                ? tr("取样：鼠标停在件上看模型框建议（浅蓝；红 = 边太少 / 纹理太弱，照样能用），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点一下退出")
                                : tr("取样只给匹配条目（形状 / 灰度 / 形变匹配）的模型框：工具选「模型框」，有图且不在训练时可用"));
    {
        const QSignalBlocker blockTouch(m_pBtnTouch);  // 20261031 ZJH 程序化改勾选不发信号
        m_pBtnTouch->setChecked(m_bTouch);             // 20261031 ZJH 按下状态跟着取样开没开
    }
    // 20261031 ZJH 掩模：多模板那份都有，单份看能力表有没有掩模键（20261104 ZJH P5-6：负区域并进掩模工具，两层有一层能涂就能点）
    // 20261104 ZJH 评审 4：训练中还在涂抹时这一颗照亮（涂抹不随训练收起；训练期间涂的笔回来作废那次、按最新的再训）
    m_pBtnMask->setEnabled(bModel && (!bBusy || m_bPainting) && (m_pCtl->maskCapable() || m_pCtl->clutterCapable()));
    // 20261011 ZJH Q2c-T10 负区域：单份看能力表有没有这个键；多模板那一份（形状匹配）每份都有
    m_pBtnClutter->setEnabled(bModel && !bBusy && (pE->nTemplate >= 0 || !keys.strClutterKey.isEmpty()));
    m_pBtnOrigin->setEnabled(bModel && !bBusy && keys.bOrigin);            // 20261031 ZJH 原点：能力表里有原点才可点
    // 20261106 ZJH 现场简化 P1c：搜索框——有这两个键的模板类才露（几何定位的搜索框在模型框那颗上，精简态也不露）；「整幅图」只在搜索框工具且有框时露
    m_pBtnSearch->setVisible(bModel && keys.bSearchBox && !m_bProduction);
    m_pBtnSearch->setEnabled(bModel && !bBusy && keys.bSearchBox);
    m_pBtnSearchClear->setVisible(bModel && keys.bSearchBox && !m_bProduction && m_pCtl->tool() == TplTool::Search && !m_pCtl->searchBox().isEmpty());
    m_pBtnSearchClear->setEnabled(!bBusy);
    // 20261106 ZJH 现场简化 P2：「放到图形中心」只在定位点工具下露
    m_pBtnOriginCenter->setVisible(bModel && keys.bOrigin && !m_bProduction && m_pCtl->tool() == TplTool::Origin);
    m_pBtnOriginCenter->setEnabled(!bBusy);
    syncPosStrip();   // 20261106 ZJH 现场简化 P3：位置条跟上
    m_pBtnErase->setEnabled(bModel && !bBusy && m_pCtl->eraseCapable());   // 20261026 ZJH P2-t5
    {
        const QSignalBlocker block(m_pSource);  // 20261031 ZJH 程序化改来源不发信号
        m_pSource->setCurrentIndex(static_cast<int>(m_pCtl->imageSource()));  // 20261031 ZJH 来源下拉对上控制器
    }
    m_pBtnTrain->setEnabled(bModel && !bBusy && m_nLevelView == 0);       // 20261031 ZJH 能编辑且不忙才可训练（20261111 ZJH S3：看金字塔层时灰）
    m_pDrawCard->setEnabled(m_nLevelView == 0);   // 20261111 ZJH S3：看金字塔层时画模板卡（工具、重新框、取样、建议）整张灰着：只读查看
    {
        QString strTestWhy;   // 20261106 ZJH 现场简化 P4：「测试」能不能点（悬停说为什么灰）
        const bool bTestable = m_pCtl->canTest(&strTestWhy);
        m_pBtnTest->setEnabled(bTestable && m_nLevelView == 0);   // 20261111 ZJH S3：看金字塔层时灰（只读查看，不拍不测）
        m_pBtnTest->setText(m_pCtl->testing() ? tr("测试中…") : tr("测试"));
        m_pBtnTest->setToolTip(bTestable ? tr("现拍一张（产线在跑用最近一帧；不钉成调机图、不动平台），拿线上那份模板找一次：图上画结果，提示行说分数与位置")
                                         : strTestWhy);
    }
    m_pEffect->setEffect(m_pCtl->currentEffect());   // 20261026 ZJH 评审 M6：查找期参数改了（判定线 / 角度窗）效果条当场跟上，不等重评
    m_pBtnTrain->setText(bBusy ? tr("训练中…") : (m_bProduction ? tr("用当前帧重训") : tr("训练")));   // 20261011 ZJH Q3-T6 精简态改字
    m_pSource->setEnabled(!m_bProduction);   // 20261011 ZJH Q3-T6 精简态：图像固定当前帧
    m_pBtnOpenFile->setEnabled(!m_bProduction && pE);    // 20261101 ZJH P1-2：选着条目、不在精简态才能从文件打开
    m_pBtnPrevImage->setEnabled(m_pCtl->canStepImage());  // 20261101 ZJH P1-2：图来自某个文件才能翻（控制器判，精简态也在里面）
    m_pBtnNextImage->setEnabled(m_pCtl->canStepImage());  // 20261101 ZJH 同上
    m_pBtnDiscard->setEnabled(!bBusy && m_pCtl->draft().dirty());  // 20261031 ZJH 不忙且有草稿才可放弃
    m_pBtnStop->setVisible(bBusy);           // 20261031 ZJH 忙时才露「停止」
    // 20261031 ZJH 新增模板：不忙且选中的是形状匹配
    m_pBtnAdd->setEnabled(!bBusy && pE && pE->strToolType == QLatin1String("ShapeMatch"));
    m_pBtnRemove->setEnabled(!bBusy && pE && pE->nTemplate >= 0);  // 20261031 ZJH 删除模板：不忙且是多模板里的一份
    m_pStatus->setText(m_pCtl->statusText());                      // 20261031 ZJH 状态行
    // 20261011 ZJH 图的来历：没有图时说没有（来源下拉选了当前帧却没帧，人要看得出来）
    // 20261101 ZJH P1-1：没图时也照控制器的说法写（怎么拿到一张图），只有连说法都没有才写「（没有）」
    const QString strImgLabel = m_pCtl->imageLabel();   // 20261101 ZJH 控制器给的来源说明
    m_pImageCaption->setChipText((m_pCtl->image().IsInitialized() || !strImgLabel.isEmpty()) ? tr("图：%1").arg(strImgLabel) : tr("图：（没有）"));
    if (!bBusy) m_pProgress->setVisible(false);                    // 20261031 ZJH 不忙时进度条藏起
    syncMaskBar();       // 20261104 ZJH P5-6 涂抹条（颜色哪颗能点、有没有选区 / 复制过）
    m_bSyncing = false;  // 20261031 ZJH 程序化改完
}

// 20261031 ZJH 重建右栏：签名没变只把编辑器刷成新值，变了整份新建再换进滚动区
void TemplatePage::rebuildSide() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不建
    syncCavity();         // 20261111 ZJH S2：「穴位」区按选中条目露 / 藏并喂内容（签名没变的早退也要走：撤销 / 外部改了穴位时只有它跟得上）
    syncExtras();         // 20261111 ZJH S3：「更多」区同理（图换了、训练完、模型文件变了都要跟上）
    syncTemplateRow();    // 20261111 ZJH S3 修（评审 I5）：多模板那一份的名字 / 启用行同理（常驻控件，只在内容变时刷）
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    // 20261011 ZJH 签名：选中、状态字、线上版本、版本数、最近一次回测、查找期参数、忙、草稿
    QStringList lstSig;
    if (pE) {  // 20261031 ZJH 选中了条目才拼签名
        // 20261031 ZJH 依次拼进签名：键、状态字、线上版本、版本数，下面各行接着拼
        lstSig << pE->key() << m_pCtl->pillOf(pE->key()) << QString::number(m_pCtl->onlineVersion()) << QString::number(m_pCtl->versionRows().size())
               << QString::fromUtf8(QJsonDocument(m_pCtl->lastBacktest()).toJson(QJsonDocument::Compact))
               << m_pCtl->liveParams().keys().join(QLatin1Char(','))   // 20261011 ZJH Q2c 评审 F2：只看结构；值变了原地刷，不重建
               << QString::fromUtf8(QJsonDocument::fromVariant(m_pCtl->draft().modelParams).toJson(QJsonDocument::Compact))   // 20261011 ZJH Q2c 评审 F23：草稿里的建模键
               // 20261026 ZJH P2-t1 评审 M4：线上建模值（属性表 / 撤销改了线上键时编辑器闭包里的旧值要换掉）
               // 20261105 ZJH P6 评审 4：几何定位的线上值就是右栏那些值（含框）——不进签名（值变了原地刷，不整栏重建、不丢焦点）
               << (pE->eKind == TrainKind::Locator ? QString() : QString::fromUtf8(QJsonDocument::fromVariant(m_pCtl->onlineModel()).toJson(QJsonDocument::Compact)))
               << QString::number(m_pCtl->busy()) << QString::number(m_bProduction)   // 20261011 ZJH Q3-T6 进出精简态右栏要重建
               << QString::number(m_pCtl->savingImage())   // 20261015 ZJH Q12c 评审 A-I1：存图期间计数器 / 存图按钮灰掉
               << QString::number(m_pCtl->draft().dirty()) << QString::number(m_pCtl->draft().bOrigin)
               // 20261011 ZJH Q2c-T10 先改掩模再改负区域时 dirty 不变，右栏那两行也要跟上
               << QString::number(m_pCtl->draft().bMask) << QString::number(m_pCtl->draft().bMaskCleared)
               << QString::number(m_pCtl->draft().bClutter) << QString::number(m_pCtl->draft().bClutterCleared)
               // 20261026 ZJH P2-t1：训练摘要换了（重训 / 撤回）右栏的自动值要跟上
               << m_pCtl->currentModelJson().value(QStringLiteral("trainedAt")).toString()
               // 20261026 ZJH P2-t3：查找期自动勾、告警
               << QString::number(m_pCtl->liveAuto(QLatin1String(kTplAutoScore))) << QString::number(m_pCtl->liveAuto(QLatin1String(kTplAutoAngle)))
               << m_pCtl->warnings().join(QLatin1Char('|'))
               // 20261105 ZJH P6-2 几何定位：露哪些参数（Blob 换了分割方式等显示条件变了要重建）
               << m_pCtl->locatorParamKeys().join(QLatin1Char(','))
               // 20261111 ZJH S3：体检判词（换图 / 改框后变）、装包留下的警告行
               << ((m_pCtl->extras() && m_pCtl->extras()->healthShown()) ? m_pCtl->extras()->health().strVerdict : QString())
               << (m_pCtl->extras() ? m_pCtl->extras()->importWarning() : QString())
               // 20261111 ZJH S3：「自动建议模型区」亮不亮（有没有图、在不在训练）
               << QString::number(m_pCtl->extras() && m_pCtl->extras()->suggestCapable(nullptr) && !m_bProduction);
    }
    const QString strSig = lstSig.join(QLatin1Char('\n'));  // 20261031 ZJH 各项按换行连成签名
    if (strSig == m_strSideSig && m_pSide) {                // 20261031 ZJH 签名没变且右栏建过
        syncLiveEditors();   // 20261011 ZJH Q2c 评审 F2：结构没变，只把编辑器刷成新值
        return;              // 20261031 ZJH 不重建
    }
    if (!m_pSideHost) return;  // 20261104 ZJH P3b：容器交给宿主后宿主先没了（窗口收尾）：不再建
    m_strSideSig = strSig;     // 20261031 ZJH 记下新签名
    m_nVersionRows = 0;        // 20261031 ZJH 版本行数从零重数
    QWidget* pOld = m_pSide.data();   // 20261104 ZJH P3b：旧的那一份（新的建好后换下、推迟删）
    m_pSide = new QWidget();   // 20261011 ZJH setWidget 会删掉旧的那个（20261104 ZJH P3b：建好后换进常驻容器，旧的由下面 fnInstall 换下）
    // 20261104 ZJH P3b：新内容换进常驻容器——旧的先摘下藏起、推迟删（编辑器 / 按钮可能正在自己的信号里：Q2c 评审 F2），新的摆进去露出；
    // 原来是滚动区 takeWidget / setWidget 换一份，容器交到整页右栏后滚动区不在了，换在容器里两处都成立
    auto fnInstall = [this, pOld] {
        QLayout* pHostL = m_pSideHost->layout();   // 20261104 ZJH 容器的竖排
        if (pOld) {                       // 20261104 ZJH 有旧的
            pHostL->removeWidget(pOld);   // 20261104 ZJH 摘出竖排
            pOld->hide();                 // 20261104 ZJH 藏起（同原来 takeWidget 换父时的藏）
            pOld->deleteLater();          // 20261104 ZJH 等回到事件循环再删
        }
        pHostL->addWidget(m_pSide);       // 20261104 ZJH 新的摆进去（换父进容器）
        if (m_pExtrasPanel) {             // 20261111 ZJH S3：「更多」区常驻，新内容后面接着摆（先摘再加 = 挪到最后；后面是穴位区）
            pHostL->removeWidget(m_pExtrasPanel);
            static_cast<QBoxLayout*>(pHostL)->addWidget(m_pExtrasPanel);
        }
        if (m_pCavityBox) {               // 20261111 ZJH S2：穴位区常驻，新内容后面接着摆（先摘再加 = 挪到最后）
            pHostL->removeWidget(m_pCavityBox);
            static_cast<QBoxLayout*>(pHostL)->addWidget(m_pCavityBox, 1);   // 20261111 ZJH 多出来的高度归它（同建它时；容器是竖排 QVBoxLayout）
        }
        m_pSide->show();                  // 20261104 ZJH 当场露出（同原来 setWidget 里的 show；不等排着的显示）
        emit sideRebuilt();               // 20261104 ZJH 宿主据此重给参数面板跳过的键
    };
    auto* pLay = new QVBoxLayout(m_pSide);                        // 20261031 ZJH 右栏竖排
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    m_pSideTitle = sectionLabel(pE ? pE->strLabel : tr("左边选一个模板"), m_pSide);  // 20261031 ZJH 标题：选中条目的名字，没选时一句提示
    m_pSideTitle->setWordWrap(true);  // 20261031 ZJH 长标题折行
    pLay->addWidget(m_pSideTitle);    // 20261031 ZJH 标题摆在顶上
    if (!pE) {                        // 20261031 ZJH 没选条目
        // 20261028 ZJH P3-g（审核 V12）：没选模板时右栏原来只有顶上一行「左边选一个模板」，改成居中的空状态；
        // 标题标签留着但藏起（sideTitle() 照旧读得到这句，用例与别处不受影响）
        m_pSideTitle->hide();   // 20261028 ZJH 标题标签藏起（字留着）
        auto* pEmpty = new EmptyState(m_pSide);   // 20261028 ZJH 空状态（随右栏一起换）
        pEmpty->setContent(QString::fromLatin1(icons::kEmptySelect), tr("左边选一个模板"), tr("它的模型框、参数、回测与版本列在这里"));   // 20261028 ZJH 图标 + 标题 + 说明
        pLay->addWidget(pEmpty, 1);   // 20261028 ZJH 占满右栏（空状态自己上下居中，不再要弹簧）
        m_mapLiveEditors.clear();     // 20261104 ZJH P3b：编辑器表清空（旧编辑器随旧内容删；守卫指针本来也会空，这里不留旧键）
        fnInstall();                  // 20261011 ZJH Q2c 评审 F2：旧的推迟删（不在它自己的信号里删）；20261104 ZJH P3b：换进常驻容器
        return;  // 20261031 ZJH 没选条目，到此为止
    }
    const bool bBusy = m_pCtl->busy();                 // 20261031 ZJH 忙时编辑器都灰
    pLay->addWidget(valueLabel(tr("状态：%1").arg(m_pCtl->pillOf(pE->key())), m_pSide));  // 20261031 ZJH 状态字（同清单右侧那列）
    // 20261111 ZJH S3：「自动建议模型区」——窗口建模页的同名按钮：在眼前这张图上猜一个模型框放进草稿（同手拖：已改未训练、可撤销、训练才生效）。
    // 放在右栏（不放画模板卡：卡里每多一颗按钮，中栏最小宽就多 84，整页被撑出 1600 的窗口）；模板类露，生产精简态不露；灰着悬停说原因
    if (pE->eKind == TrainKind::Template && m_pCtl->extras() && !m_bProduction) {
        QString strSugWhy;   // 20261111 ZJH 不能建议的原因
        const bool bSug = m_pCtl->extras()->suggestCapable(&strSugWhy);
        auto* pSug = new QPushButton(tr("自动建议模型区"), m_pSide);
        pSug->setObjectName(QStringLiteral("tplSuggest"));   // 20261111 ZJH 用例按名字找
        pSug->setEnabled(bSug);
        pSug->setToolTip(bSug ? tr("在眼前这张图上自动猜一个模型框（大津法分割 + 最大连通域，两个极性都试）放进草稿：拖手柄再调、点「训练」生效；猜不出会说原因，不动画面")
                              : strSugWhy);
        connect(pSug, &QPushButton::clicked, this, [this] { onSuggestBox(); });
        pLay->addWidget(pSug);
    }
    // 20261111 ZJH S3：模型区体检——窗口建模页的体检判词（checkModelRoi）：只在框过之后、有图时露；有问题时按警示色；不弹窗
    if (pE->eKind == TrainKind::Template && m_pCtl->extras() && m_pCtl->extras()->healthShown()) {
        const ModelHealth health = m_pCtl->extras()->health();   // 20261111 ZJH 眼前这张图上模型框的体检
        QLabel* pHealth = valueLabel(tr("模型区体检：%1").arg(health.strVerdict), m_pSide);
        pHealth->setObjectName(QStringLiteral("tplHealth"));   // 20261111 ZJH 用例按名字找
        pHealth->setProperty("level", health.bWarn ? 2 : (health.bValid ? 1 : 0));   // 20261111 ZJH 警示 2 / 正常 1 / 量不出 0（主题按级别上色）
        pLay->addWidget(pHealth);
    }
    // 20261111 ZJH S3 修（评审 S6）：装模板包时「包里有、但这个工具不认 / 这一份用不上」的参数被跳过了——在右栏留一行警告（提示行会被随后的训练提示冲掉），直到换条目或下一次装包
    if (m_pCtl->extras() && !m_pCtl->extras()->importWarning().isEmpty()) {
        QLabel* pWarn = valueLabel(m_pCtl->extras()->importWarning(), m_pSide);
        pWarn->setObjectName(QStringLiteral("tplImportWarn"));   // 20261111 ZJH 用例按名字找
        pWarn->setProperty("level", 2);                          // 20261111 ZJH 警告色
        pLay->addWidget(pWarn);
    }
    // 20261104 ZJH P3b（设计 §4 P3「参数名列定宽、不折行……『自动』勾单独一列对齐」，原型 paramsHtml 的 prow：名称 | 值 | 尾巴）：
    // 键值、告警、查找期参数、建模参数（含高级）摆进同一张三列网格——名称一列定宽（同整页右栏的参数面板，两边编辑器一列对齐）、
    // 值一列吃剩下的宽、「自动」勾单独一列。原来键值与查找期各一个表单、建模一张网格、高级再一张，名称用会折行的标签：
    // 右栏窄时第一列被挤成一字一行，三处的「自动」勾也各在各的位置
    auto* pGrid = new QGridLayout();                     // 20261104 ZJH 三列网格
    pGrid->setContentsMargins(0, 0, 0, 0);               // 20261104 ZJH 贴边（外面竖排留了边）
    pGrid->setHorizontalSpacing(uiTokens().nSpace2);     // 20261104 ZJH 列与列之间 8（同参数面板）
    pGrid->setVerticalSpacing(uiTokens().nSpace1);       // 20261104 ZJH 行与行之间 4（同参数面板）
    pGrid->setColumnStretch(1, 1);                       // 20261104 ZJH 值一列吃剩下的宽
    int nGridRow = 0;                                    // 20261104 ZJH 网格行号
    // 20261104 ZJH 一行键值：名称 | 值（跨值与「自动」两列；长路径折行）
    auto fnKv = [&](const QString& strKey, const QString& strName, const QString& strValue) {
        pGrid->addWidget(nameLabel(strName, strKey, QString()), nGridRow, 0);    // 20261104 ZJH 名称
        pGrid->addWidget(valueLabel(strValue, m_pSide), nGridRow, 1, 1, 2);     // 20261104 ZJH 值
        ++nGridRow;                                                              // 20261104 ZJH 下一行
    };
    // 20261104 ZJH 一行通栏：告警、小节标题、场景、「高级」开关
    auto fnSpan = [&](QWidget* w) { pGrid->addWidget(w, nGridRow++, 0, 1, 3); };
    fnKv(QStringLiteral("@at"), tr("用在"), tr("%1 / %2").arg(pE->strStation, pE->strNode));   // 20261031 ZJH 用在：工位 / 节点
    fnKv(QStringLiteral("@kind"), tr("方式"), trainKindText(pE->eKind));                       // 20261031 ZJH 方式：训练方式的中文名
    if (pE->eKind == TrainKind::Template) {                      // 20261102 ZJH 模板类条目
        // 20261011 ZJH Q2c 评审 F23（规格 §7 键值）：保存在——参考图所在目录（相对 recipes）
        const QString strRef = m_pCtl->onlineModel().value(QStringLiteral("refImage")).toString();
        // 20261031 ZJH 参考图路径只取目录，没有参考图写破折号
        fnKv(QStringLiteral("@saved"), tr("保存在"), strRef.isEmpty() ? tr("—") : QFileInfo(strRef).path());
        HalconCpp::HRegion hoMask;  // 20261031 ZJH 该画的掩模（只用来判有没有）
        // 20261031 ZJH 掩模一行：已清空、已改、有、无四种说法
        fnKv(QStringLiteral("@mask"), tr("掩模"), m_pCtl->draft().bMaskCleared ? tr("已清空（未训练）")
                                                   : (m_pCtl->currentMaskRegion(&hoMask) ? (m_pCtl->draft().bMask ? tr("已改（未训练）") : tr("有")) : tr("无")));
        const TemplateDraft& d = m_pCtl->draft();  // 20261031 ZJH 草稿（负区域、原点都在里面）
        // 20261011 ZJH Q2c-T10 负区域（有这个键的才列）
        if (pE->nTemplate >= 0 || !m_pCtl->currentKeys().strClutterKey.isEmpty()) {
            HalconCpp::HRegion hoClutter;          // 20261031 ZJH 该画的负区域（只用来判有没有）
            // 20261031 ZJH 负区域一行：已清空、已改、有、无四种说法
            fnKv(QStringLiteral("@clutter"), tr("负区域"), d.bClutterCleared ? tr("已清空（未训练）")
                                                           : (m_pCtl->currentClutterRegion(&hoClutter) ? (d.bClutter ? tr("已改（未训练）") : tr("有")) : tr("无")));
        }
        // 20261031 ZJH 原点一行：草稿里设过写列与行（像素，未训练），没设写破折号
        fnKv(QStringLiteral("@origin"), tr("定位点"), d.bOrigin ? tr("(%1, %2) px（未训练）").arg(d.dOriginCol, 0, 'f', 1).arg(d.dOriginRow, 0, 'f', 1) : tr("—"));
    }
    m_mapLiveEditors.clear();   // 20261031 ZJH 编辑器表重来（旧编辑器随旧右栏删）（20261104 ZJH P3b：挪到这里——训练集 / 交付包条目也清）
    m_pNumMatchesRow.clear();   // 20261111 ZJH 旧右栏的提示行随旧右栏删，这一份下面重新建

    // 20261102 ZJH 模板类：告警、参数、建模参数（20261104 ZJH P3b：同一张网格；回测、版本在网格下面）
    // 20261105 ZJH P6-2 几何定位也走这一段：只有「参数（改了就生效）」（告警、建模参数都是模板类才有，这里交回空）
    if (pE->eKind == TrainKind::Template || pE->eKind == TrainKind::Locator) {
        // ---- 20261026 ZJH P2-t3（D-o）：告警带建议 ----
        for (const QString& strWarn : m_pCtl->warnings()) {
            QLabel* pWarn = valueLabel(strWarn, m_pSide);                      // 20261031 ZJH 一条告警一行
            pWarn->setObjectName(QStringLiteral("tplWarn"));                   // 20261031 ZJH 起对象名，便于按名找到告警行
            pWarn->setProperty("level", 2);   // 20261026 ZJH 黄 / 橙（主题按 level 着色）
            fnSpan(pWarn);                    // 20261031 ZJH 摆进右栏（20261104 ZJH P3b：网格里通栏一行）
        }
        // ---- 参数：改了就生效 ----
        fnSpan(sectionLabel(tr("参数（改了就生效，记审计）"), m_pSide));   // 20261104 ZJH P3b：网格里通栏一行
        const QVariantMap live = m_pCtl->liveParams();  // 20261031 ZJH 查找期键当前值
        // 20261105 ZJH P6-2 几何定位按规格顺序、只列露着的（框在图上改）；模板类照旧
        const QStringList lstLiveKeys = pE->eKind == TrainKind::Locator ? m_pCtl->locatorParamKeys() : live.keys();
        // 20261031 ZJH 每个查找期键一行编辑器，按规格类型挑控件
        for (const QString& strKey : lstLiveKeys) {
            const QVariant varNow = live.value(strKey);   // 20261105 ZJH 此刻的值
            const abi::ParamSpec s = m_pCtl->specOf(strKey);  // 20261031 ZJH 规格（类型、范围、说明）
            QWidget* pEditor = nullptr;                       // 20261031 ZJH 这一行的编辑器
            if (s.type == abi::ParamType::Enum) {             // 20261031 ZJH 枚举：下拉
                auto* pCombo = new QComboBox(m_pSide);        // 20261031 ZJH 下拉编辑器
                installWheelGuard(pCombo);                    // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
                // 20261031 ZJH 逐项加：显示文字没写就用值本身
                for (int i = 0; i < s.lstEnumValue.size(); ++i) pCombo->addItem(s.lstEnumText.value(i, s.lstEnumValue.at(i).toString()), s.lstEnumValue.at(i));
                pCombo->setCurrentIndex(std::max(0, pCombo->findData(varNow)));                 // 20261031 ZJH 选中此刻的值，找不到选第一项
                // 20261031 ZJH 用户选了一项：值变了才写
                connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, strKey, pCombo](int) {
                    if (m_pCtl->liveParams().value(strKey) == pCombo->currentData()) return;   // 20261011 ZJH Q2c 评审 F2：没变不写
                    m_pCtl->setLive(strKey, pCombo->currentData());  // 20261031 ZJH 改了就生效（交控制器写）
                });
                pEditor = pCombo;  // 20261031 ZJH 这一行用下拉
            } else if (s.type == abi::ParamType::Int) {              // 20261031 ZJH 整数：整数框
                auto* pSpin = new QSpinBox(m_pSide);  // 20261031 ZJH 整数框
                installWheelGuard(pSpin);             // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
                // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
                pSpin->setRange(s.varMin.isValid() ? s.varMin.toInt() : -1000000, s.varMax.isValid() ? s.varMax.toInt() : 1000000);
                if (strKey == QLatin1String("numMatches") && pSpin->minimum() == 0) pSpin->setSpecialValueText(tr("全部"));   // 20261111 ZJH 查找个数下限为 0（灰度 / 形变）：0 = 找全部，框里显示「全部」
                pSpin->setValue(varNow.toInt());  // 20261031 ZJH 填上此刻的值
                // 20261031 ZJH 编辑完（回车或失焦）：值变了才写
                connect(pSpin, &QSpinBox::editingFinished, this, [this, strKey, pSpin] {
                    if (m_pCtl->liveParams().value(strKey).toInt() == pSpin->value()) return;   // 20261011 ZJH Q2c 评审 F2：没变不写（失焦也会发）
                    m_pCtl->setLive(strKey, pSpin->value());  // 20261031 ZJH 改了就生效
                });
                pEditor = pSpin;  // 20261031 ZJH 这一行用整数框
            } else if (s.type == abi::ParamType::Bool) {      // 20261031 ZJH 布尔：勾选框
                auto* pCheck = new QCheckBox(m_pSide);  // 20261031 ZJH 勾选框
                pCheck->setChecked(varNow.toBool());  // 20261031 ZJH 勾上此刻的值
                // 20261031 ZJH 勾选一变就写（改了就生效）
                connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { m_pCtl->setLive(strKey, b); });
                pEditor = pCheck;                       // 20261031 ZJH 这一行用勾选框
            } else {  // 20261031 ZJH 其余按小数
                auto* pSpin = new QDoubleSpinBox(m_pSide);  // 20261031 ZJH 小数框
                installWheelGuard(pSpin);                   // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
                pSpin->setDecimals(std::max(0, s.nDecimals));  // 20261031 ZJH 小数位数取规格（不小于 0）
                // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
                pSpin->setRange(s.varMin.isValid() ? s.varMin.toDouble() : -1.0e6, s.varMax.isValid() ? s.varMax.toDouble() : 1.0e6);
                pSpin->setValue(varNow.toDouble());        // 20261031 ZJH 填上此刻的值
                if (!s.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + s.strSuffix);                       // 20261031 ZJH 规格带单位就挂后缀
                // 20261031 ZJH 编辑完（回车或失焦）：值变了才写
                connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strKey, pSpin] {
                    if (std::abs(m_pCtl->liveParams().value(strKey).toDouble() - pSpin->value()) < 1e-12) return;   // 20261011 ZJH Q2c 评审 F2：没变不写
                    m_pCtl->setLive(strKey, pSpin->value());  // 20261031 ZJH 改了就生效
                });
                pEditor = pSpin;  // 20261031 ZJH 这一行用小数框
            }
            pEditor->setEnabled(!bBusy);  // 20261031 ZJH 忙时灰
            pEditor->setToolTip(s.strTip);                   // 20261031 ZJH 悬停取规格说明
            m_mapLiveEditors.insert(strKey, pEditor);        // 20261031 ZJH 记进编辑器表（值变了原地刷）
            // 20261104 ZJH P3b：名称（定宽、不折行、悬停全名 + 规格说明）在第一列、编辑器在第二列
            pGrid->addWidget(nameLabel(m_pCtl->specLabel(strKey), strKey, s.strTip), nGridRow, 0);
            pGrid->addWidget(pEditor, nGridRow, 1);
            // 20261026 ZJH P2-t3（裁定 P2t-3）：最低分数、角度范围可以「自动（按实拍）」——勾着时值由训练按最近的生产图定，编辑器灰着
            const QString strFlag = tplAutoFlagOf(strKey);   // 20261026 ZJH 这一行归哪个自动标志
            if (!strFlag.isEmpty() && m_pCtl->liveAutoCapable(strFlag)) {  // 20261031 ZJH 这一行有自动档且这条能开
                const bool bAutoOn = m_pCtl->liveAuto(strFlag);      // 20261031 ZJH 自动此刻开着没有
                const QJsonObject jsLast = m_pCtl->lastBacktest();   // 20261026 ZJH 依据记在最近一次回测里
                // 20261031 ZJH 依据：最低分数读「autoScoreBasis」，角度读「autoAngleBasis」
                const QString strBasis = jsLast.value(strFlag == QLatin1String(kTplAutoScore) ? QStringLiteral("autoScoreBasis") : QStringLiteral("autoAngleBasis")).toString();
                pEditor->setEnabled(!bBusy && !bAutoOn);        // 20261031 ZJH 自动开着时编辑器灰
                // 20261031 ZJH 自动开着时悬停说依据，没有依据说下次训练定
                if (bAutoOn) pEditor->setToolTip(strBasis.isEmpty() ? tr("自动：下次训练按最近的生产图定") : tr("自动：%1").arg(strBasis));
                if (strKey != QLatin1String("angleExtent")) {   // 20261026 ZJH 角度一个勾管两行（挂在起始角那行）
                    // 20261104 ZJH P3b：「自动」勾单独摆在第三列（原来与编辑器挤在同一行的小横排里，和建模参数那一列对不齐）
                    auto* pAuto = new QCheckBox(tr("自动"), m_pSide);  // 20261031 ZJH 「自动」勾
                    pAuto->setObjectName(QStringLiteral("tplLiveAuto_") + strFlag);  // 20261031 ZJH 对象名带标志（用例按名找）
                    pAuto->setChecked(bAutoOn);                   // 20261031 ZJH 勾上此刻开没开
                    pAuto->setEnabled(!bBusy);                    // 20261031 ZJH 忙时灰
                    // 20261031 ZJH 悬停说自动怎么定（最低分数、角度各一句）
                    pAuto->setToolTip(strFlag == QLatin1String(kTplAutoScore) ? tr("按实拍定：最弱的真实实例 − 0.05，钳 0.30–0.80")
                                                                              : tr("按实拍定：对称，半宽 = 实拍最大角 + 5°，至少 ±10°"));
                    // 20261031 ZJH 勾选一变：开关自动，右栏推到下一轮重建
                    connect(pAuto, &QCheckBox::toggled, this, [this, strFlag](bool bOn) {
                        m_strSideSig.clear();                 // 20261026 ZJH 评审：不论成没成都重建（权限拒了勾选框要回弹）
                        m_pCtl->setLiveAuto(strFlag, bOn);    // 20261031 ZJH 让控制器开 / 关这个自动
                        scheduleRefresh();                    // 20261026 ZJH 推到下一轮（勾选框正在自己的信号里）
                    });
                    pGrid->addWidget(pAuto, nGridRow, 2);     // 20261031 ZJH 勾摆在行尾（20261104 ZJH P3b：第三列）
                }
            }
            ++nGridRow;   // 20261104 ZJH P3b：下一行
            // 20261111 ZJH 用户 11-11：「查找个数」这一行下面接提示行——找多个时下游工具只量排第 1 的，要每个都量得打开「逐个检测」（专家参数，在整页右栏下面的参数面板里）；
            // 这里给一颗「打开逐个检测」就地打开（走控制器、进撤销栈）。行总是建（工具规格里有逐个检测才建），显隐由 syncNumMatchesHint 按个数与开关定
            if (strKey == QLatin1String("numMatches") && !m_pCtl->specOf(QStringLiteral("perInstance")).strKey.isEmpty()) {
                auto* pRow = new QWidget(m_pSide);   // 20261111 ZJH 提示行容器（对象名给用例找）
                pRow->setObjectName(QStringLiteral("tplNumMatchesRow"));
                auto* pRowLay = new QVBoxLayout(pRow);   // 20261111 ZJH 竖排：提示字、按钮
                pRowLay->setContentsMargins(0, 0, 0, 0);
                pRowLay->setSpacing(uiTokens().nSpace1);
                QLabel* pHintLab = valueLabel(tr("找到多个时，下游工具只量排第 1 的那个；要每个都量，打开「逐个检测」"), pRow);   // 20261111 ZJH 提示字（折行）
                pHintLab->setObjectName(QStringLiteral("tplNumMatchesHint"));
                pHintLab->setToolTip(m_pCtl->specOf(QStringLiteral("perInstance")).strTip);   // 20261111 ZJH 悬停取逐个检测的规格说明（代价与注意事项）
                pRowLay->addWidget(pHintLab);
                auto* pOn = new QPushButton(tr("打开逐个检测"), pRow);   // 20261111 ZJH 就地打开的按钮
                pOn->setObjectName(QStringLiteral("tplPerInstanceOn"));
                pOn->setEnabled(!bBusy);   // 20261111 ZJH 忙时灰（同右栏别的编辑器）
                // 20261111 ZJH 点了：交控制器写（权限不够 / 写不进时控制器自己提示；成了提示行随 changed 收起）
                connect(pOn, &QPushButton::clicked, this, [this] {
                    QString strErr;   // 20261111 ZJH 写不进的原因（控制器已提示，这里不用）
                    m_pCtl->setPerInstance(true, &strErr);
                });
                pRowLay->addWidget(pOn, 0, Qt::AlignLeft);
                pGrid->addWidget(pRow, nGridRow++, 0, 1, 3);   // 20261111 ZJH 通栏摆在查找个数这一行下面
                m_pNumMatchesRow = pRow;   // 20261111 ZJH 记下（值变了原地显隐）
                pRow->setVisible(m_pCtl->numMatchesHintDue());   // 20261111 ZJH 建好当场按此刻的个数与开关显隐
            }
        }

        // ---- 20261011 ZJH Q2c 评审 F23（规格 §7）：建模参数；灰度匹配的角度窗是建模输入，在这里改进草稿、训练生效才写 ----
        // 20261026 ZJH P2-t1（D-o）：一行 = 名称 | 值（自动时写自动成了多少）| ☑自动；形状匹配的建模键都能改；专家 / 隐藏档折进「高级」
        const QVector<TplParamRow> vecModelRows = m_pCtl->modelRows();   // 20261026 ZJH 建模参数行（下面的版本表另有 rows）
        if (!vecModelRows.isEmpty()) {                      // 20261031 ZJH 有建模参数才列这一节
            // 20261026 ZJH P2-t4：调机态改了马上重训（D-p），生产态要点「用当前帧重训」（20261104 ZJH P3b：网格里通栏一行）
            fnSpan(sectionLabel(m_pCtl->liveRetrain() ? tr("建模参数（改了马上重训）") : tr("建模参数（改了要训练）"), m_pSide));
            const QString strScene = m_pCtl->sceneText();   // 20261026 ZJH 场景（P2t-9）
            // 20261031 ZJH 有场景才写一行（20261104 ZJH P3b：网格里通栏一行）
            if (!strScene.isEmpty()) fnSpan(valueLabel(tr("场景：%1").arg(strScene), m_pSide));
            const QStringList lstDraftable = m_pCtl->draftModelKeys();  // 20261031 ZJH 能进草稿的建模键
            // 20261104 ZJH P3b：现场档几行先摆，再摆「高级」开关，高级几行摆在同一张网格里（缺省藏）——原来高级是另一张网格，三列各宽各的、「自动」一列对不齐
            int nAdv = 0;   // 20261026 ZJH 高级项数
            for (const TplParamRow& row : vecModelRows) {
                if (row.bAdvanced) {   // 20261104 ZJH 高级档：后面摆
                    ++nAdv;            // 20261104 ZJH 数一项
                    continue;          // 20261104 ZJH 先跳过
                }
                // 20261026 ZJH 评审 M5：生产精简态只看不改（建模键回调机页改，同掩模 / 负区域）
                const bool bEditable = lstDraftable.contains(row.strKey) && !m_bProduction;
                addModelRow(pGrid, nGridRow++, row, bEditable, bBusy);   // 20261031 ZJH 其余摆进现场档网格（20261104 ZJH P3b：同一张网格）
            }
            if (nAdv > 0) {   // 20261026 ZJH 有高级项才给开关
                auto* pAdvBtn = new QPushButton(tr("高级（%1 项）").arg(nAdv), m_pSide);   // 20261028 ZJH P3-b：字里去掉了 ▾ ▸（开合由箭头图标表示）
                pAdvBtn->setObjectName(QStringLiteral("tplModelAdvancedToggle"));     // 20261031 ZJH 对象名（用例按名找）
                pAdvBtn->setFlat(true);  // 20261031 ZJH 扁平按钮，像一行可点的字
                pAdvBtn->setIcon(themedIcon(QString::fromLatin1(m_bAdvancedOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261028 ZJH 开着朝下、收着朝右
                pAdvBtn->setLayoutDirection(Qt::RightToLeft);   // 20261028 ZJH 箭头摆在字后面（同原来 ▾ ▸ 在字后）
                fnSpan(pAdvBtn);                                // 20261031 ZJH 开关摆进右栏（20261104 ZJH P3b：网格里通栏一行）
                QVector<QWidget*> vecAdv;                       // 20261104 ZJH P3b：高级几行摆进去的部件（开合一起露 / 藏）
                for (const TplParamRow& row : vecModelRows) {   // 20261104 ZJH 高级档逐行
                    if (!row.bAdvanced) continue;               // 20261104 ZJH 现场档上面摆过了
                    const bool bEditable = lstDraftable.contains(row.strKey) && !m_bProduction;   // 20261026 ZJH 评审 M5：生产精简态只看不改
                    addModelRow(pGrid, nGridRow++, row, bEditable, bBusy, &vecAdv);   // 20261031 ZJH 高级档摆进网格，部件收下
                }
                for (QWidget* w : vecAdv) w->setVisible(m_bAdvancedOpen);   // 20261031 ZJH 高级区按记住的状态显隐
                // 20261028 ZJH 点「高级」：开合切换，同步换箭头图标
                connect(pAdvBtn, &QPushButton::clicked, this, [this, pAdvBtn, vecAdv] {
                    m_bAdvancedOpen = !m_bAdvancedOpen;   // 20261026 ZJH 记住（重建右栏时保持）
                    for (QWidget* w : vecAdv) w->setVisible(m_bAdvancedOpen);   // 20261031 ZJH 高级区按新状态显隐（20261104 ZJH P3b：逐个部件）
                    pAdvBtn->setIcon(themedIcon(QString::fromLatin1(m_bAdvancedOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261028 ZJH P3-b：只换箭头（字不变）
                });
            }
        }
    }
    pLay->addLayout(pGrid);   // 20261104 ZJH P3b：键值 + 参数网格摆进右栏（回测、版本、训练集按钮在它下面）

    if (pE->eKind == TrainKind::Template) {  // 20261104 ZJH P3b：模板类接着摆回测、版本
        // ---- 最近一次回测 ----
        pLay->addWidget(sectionLabel(tr("回测（最近的生产图）"), m_pSide));
        const QJsonObject last = m_pCtl->lastBacktest();  // 20261031 ZJH 最近一次回测的摘要
        if (last.isEmpty()) {  // 20261031 ZJH 还没回测过
            pLay->addWidget(valueLabel(tr("还没回测过；训练后会自动回测"), m_pSide));  // 20261031 ZJH 说明训练后会自动回测
        } else {               // 20261031 ZJH 有回测：拼一行结论加时刻
            // 20261031 ZJH 回测时刻：毫秒时间戳换成「月-日 时:分」
            const QString strWhen = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(last.value(QStringLiteral("t")).toDouble())).toString(QStringLiteral("MM-dd HH:mm"));
            const bool bPass = last.value(QStringLiteral("pass")).toBool();  // 20261031 ZJH 回测通过没有
            // 20261026 ZJH P2-t3：调机态变差也照用的那一版（评审 I2：线上还是它才说）
            const bool bWorse = bPass && last.value(QStringLiteral("worse")).toBool() && last.value(QStringLiteral("version")).toInt() == m_pCtl->onlineVersion();
            // 20261031 ZJH 结论三种：生效但变差、通过、没生效（带原因）
            const QString strText = bWorse ? tr("已生效，但比调之前差：%1").arg(last.value(QStringLiteral("worseText")).toString())
                                    : bPass ? last.value(QStringLiteral("summary")).toString()
                                            : tr("没有生效：%1").arg(last.value(QStringLiteral("reason")).toString());
            QLabel* pLast = valueLabel(QStringLiteral("%1 · %2").arg(strText, strWhen), m_pSide);  // 20261031 ZJH 结论与时刻拼成一行
            pLast->setObjectName(QStringLiteral("tplLastBacktest"));  // 20261031 ZJH 起对象名，便于按名找到回测结论行
            pLast->setProperty("level", (bPass && !bWorse) ? 1 : 2);  // 20261031 ZJH 通过且没变差标成功，否则标警告（主题按级别上色）
            pLay->addWidget(pLast);  // 20261031 ZJH 摆进右栏
        }

        // ---- 版本 ----
        pLay->addWidget(sectionLabel(tr("版本"), m_pSide));
        const QVector<TplVersionRow> rows = m_pCtl->versionRows();  // 20261031 ZJH 版本表（新到旧）
        if (rows.isEmpty()) pLay->addWidget(valueLabel(tr("还没有版本，训练通过后生成"), m_pSide));  // 20261031 ZJH 一个版本都没有：说训练通过后生成
        // 20261031 ZJH 每个版本一行：文字加「线上」标记或「撤回到这一版」按钮
        for (const TplVersionRow& r : rows) {
            auto* pRow = new QHBoxLayout();  // 20261031 ZJH 这一行的横排
            auto* pText = valueLabel(QStringLiteral("v%1 · %2 · %3").arg(r.nVersion).arg(r.strTime, r.strNote), m_pSide);  // 20261031 ZJH 「v号 · 时刻 · 说明」
            pText->setToolTip(r.strUser.isEmpty() ? r.strNote : tr("%1（%2）").arg(r.strNote, r.strUser));                   // 20261031 ZJH 悬停看说明与是谁训的
            pRow->addWidget(pText, 1);       // 20261031 ZJH 文字吃剩下的宽
            if (!r.strEra.isEmpty()) {       // 20261112 ZJH 走查 D：单模板 / 多模板时期的版本：行尾先标时期（悬停说清为什么不能撤回）
                auto* pEra = new QLabel(r.strEra, m_pSide);   // 20261112 ZJH 时期小标
                pEra->setObjectName(QStringLiteral("tplVersionEra"));   // 20261112 ZJH 起对象名，便于用例按名找到
                pEra->setProperty("level", 2);                          // 20261112 ZJH 按警示级别上色
                pEra->setToolTip(r.strNoRevertWhy);                     // 20261112 ZJH 悬停说明
                pRow->addWidget(pEra);                                  // 20261112 ZJH 摆在文字后
            }
            if (r.bOnline) {                 // 20261031 ZJH 线上这一版
                auto* pOnline = new QLabel(tr("线上"), m_pSide);  // 20261031 ZJH 只标「线上」
                pOnline->setProperty("level", 1);               // 20261031 ZJH 按成功级别上色
                pRow->addWidget(pOnline);                       // 20261031 ZJH 摆在行尾
            } else {  // 20261031 ZJH 不是线上那版：给撤回按钮
                auto* pBtn = new QPushButton(tr("撤回到这一版"), m_pSide);  // 20261031 ZJH 撤回按钮
                pBtn->setEnabled(!bBusy && r.strNoRevertWhy.isEmpty());   // 20261031 ZJH 忙时灰（20261112 ZJH 走查 D：单 / 多模板时期的版本也灰，访问层 revertTo 另有闸）
                if (!r.strNoRevertWhy.isEmpty()) pBtn->setToolTip(r.strNoRevertWhy);   // 20261112 ZJH 走查 D：悬停说明为什么撤回不了
                const int nVersion = r.nVersion;                // 20261031 ZJH 按值拷出版本号给闭包用
                // 20261031 ZJH 点了就让控制器撤回到这一版
                connect(pBtn, &QPushButton::clicked, this, [this, nVersion] { m_pCtl->revertTo(nVersion); });
                pRow->addWidget(pBtn);  // 20261031 ZJH 摆在行尾
            }
            pLay->addLayout(pRow);      // 20261031 ZJH 这一行摆进右栏
            ++m_nVersionRows;           // 20261031 ZJH 版本行数加一（用例读）
        }
    } else if (pE->eKind == TrainKind::Counter) {  // 20261031 ZJH 训练集类条目
        // ---- 训练集：计数器按钮 + 存图 ----
        pLay->addWidget(sectionLabel(tr("训练集"), m_pSide));
        const TrainKeys keys = m_pCtl->currentKeys();  // 20261031 ZJH 选中条目的键集（计数器键在里面）
        const bool bSaving = m_pCtl->savingImage();   // 20261015 ZJH Q12c 评审 A-I1：存图还没落盘——计数器（「文件夹训练」）与再存一张都先灰掉
        // 20261031 ZJH 每个计数器键一颗按钮
        for (const QString& strKey : keys.lstCounters) {
            auto* pBtn = new QPushButton(m_pCtl->specLabel(strKey), m_pSide);  // 20261031 ZJH 按钮字取参数的中文名
            pBtn->setToolTip(m_pCtl->specOf(strKey).strTip);                   // 20261031 ZJH 悬停取规格里的说明
            pBtn->setEnabled(!bSaving);   // 20261015 ZJH 存图期间灰
            // 20261031 ZJH 点了让控制器给这个计数器加一
            connect(pBtn, &QPushButton::clicked, this, [this, strKey] { m_pCtl->counterAction(strKey); });
            pLay->addWidget(pBtn);        // 20261031 ZJH 摆进右栏
        }
        auto* pSave = new QPushButton(tr("当前图存进训练文件夹"), m_pSide);  // 20261031 ZJH 存图按钮
        pSave->setEnabled(!bSaving);   // 20261015 ZJH 存图期间灰
        // 20261031 ZJH 点了让控制器把当前图存进训练文件夹（在后台线程写）
        connect(pSave, &QPushButton::clicked, this, [this] { m_pCtl->saveImageToTrainFolder(); });
        pLay->addWidget(pSave);        // 20261031 ZJH 摆进右栏
    } else if (pE->eKind == TrainKind::Package) {  // 20261031 ZJH 深度学习交付包类条目
        pLay->addWidget(sectionLabel(tr("深度学习交付包"), m_pSide));  // 20261031 ZJH 小节标题
        pLay->addWidget(valueLabel(tr("外部训练；交付包目录在工作台属性里换"), m_pSide));  // 20261031 ZJH 只说明交付包在哪换，这里没有操作
    }
    pLay->addStretch(1);  // 20261031 ZJH 余下的高度给弹簧，内容靠上
    fnInstall();          // 20261011 ZJH Q2c 评审 F2：旧的推迟删（编辑器 / 按钮可能正在自己的信号里）；20261104 ZJH P3b：换进常驻容器
    syncSideWidth();      // 20261104 ZJH P5-6：右栏在本页时按新内容定最窄
}

// 20261104 ZJH P5-6（用户 11-04 截图：对位就地模板右边参数栏左半截看不见）：右栏在本页时，最窄 = 内容要的最窄 + 竖滚动条。
// P3b 起参数行不折行（名字定宽一列、编辑器一列），内容最窄约 310 px，而右栏最窄 260、横向滚动条关着——布局只给 260 时内容被裁，
// 焦点进了右边的数值框还会把内容横着滚走（左边的名字没了）。交给整页右栏时不管（那边自己定宽）
void TemplatePage::syncSideWidth() {
    if (!m_pSideScroll || !m_pSideHost || m_bSideOut) return;   // 20261104 ZJH 交出去了 / 还没建好
    const int nBar = m_pSideScroll->style()->pixelMetric(QStyle::PM_ScrollBarExtent);   // 20261104 ZJH 竖滚动条的宽
    const int nNeed = m_pSideHost->minimumSizeHint().width() + nBar + 2 * m_pSideScroll->frameWidth();   // 20261104 ZJH 内容最窄 + 滚动条 + 边框
    m_pSideScroll->setMinimumWidth(std::max(260, nNeed));                        // 20261104 ZJH 不比原来的 260 窄
    m_pSideScroll->setMaximumWidth(std::max(360, m_pSideScroll->minimumWidth()));   // 20261104 ZJH 最宽跟着放开（不比原来的 360 窄）
    m_pSideScroll->horizontalScrollBar()->setValue(0);                           // 20261104 ZJH 先前被横着滚走过：回到最左
}

// 20261104 ZJH P3b：右栏网格第一列的参数名——定宽（同整页右栏参数面板的名字一列）、不折行、放不下从右边省略；悬停是全名（+ 规格说明）
QLabel* TemplatePage::nameLabel(const QString& strText, const QString& strKey, const QString& strTip) {
    auto* p = new QLabel(fontMetrics().elidedText(strText, Qt::ElideRight, m_nNameWidth), m_pSide);   // 20261104 ZJH 放不下省略（宽是定的，算一次就够）
    p->setObjectName(QStringLiteral("tplName:") + strKey);    // 20261104 ZJH 用例按名字找（键值行是 @ 开头的假键）
    p->setFixedWidth(m_nNameWidth);                           // 20261104 ZJH 定宽：值一列、「自动」一列对齐
    p->setToolTip(strTip.isEmpty() ? strText : strText + QLatin1Char('\n') + strTip);   // 20261104 ZJH 悬停：全名（+ 规格说明）
    p->setProperty("fullName", strText);                      // 20261104 ZJH 全名（sideText 与用例读）
    return p;                                                 // 20261104 ZJH 交回（调用方摆进网格）
}

// 20261031 ZJH 右栏「建模参数」的一行：名称 | 值或自动值 | 自动勾，bEditable 为真才给编辑器、改了进草稿
void TemplatePage::addModelRow(QGridLayout* pGrid, int nRow, const TplParamRow& row, bool bEditable, bool bBusy, QVector<QWidget*>* pvecAdded) {
    const QString strKey = row.strKey;   // 20261026 ZJH 这一行的键
    // 20261026 ZJH 名称：草稿里改过的带「*」（还没训练）（20261104 ZJH P3b：定宽不折行，悬停全名 + 规格说明）
    QLabel* pName = nameLabel(row.bDrafted ? row.spec.strLabel + QStringLiteral(" *") : row.spec.strLabel, strKey, row.spec.strTip);
    pGrid->addWidget(pName, nRow, 0);    // 20261031 ZJH 第一格：名称
    if (pvecAdded) pvecAdded->push_back(pName);   // 20261104 ZJH P3b：高级行的部件收下（开合一起露 / 藏）
    // 20261026 ZJH 依据与自动值放悬停（右栏窄，一行只摆三格）
    QString strTip = row.spec.strTip;
    if (row.bAutoCapable) {              // 20261031 ZJH 有自动档：悬停换成依据与自动值
        // 20261031 ZJH 还没读到自动值说重训后显示，读到了写出来
        strTip = row.strAutoValue.isEmpty() ? tr("自动：%1（重训后显示自动成了多少）").arg(row.strBasis)
                                            : tr("自动 = %1：%2").arg(row.strAutoValue, row.strBasis);
    }
    QWidget* pValue = nullptr;   // 20261026 ZJH 第二格
    if (row.bAutoCapable && row.bAuto) {  // 20261031 ZJH 勾着自动
        // 20261026 ZJH 自动着：写自动成了多少（没训练过说训练后显示）
        // 20261026 ZJH 评审 M7：旧模型的摘要没记这些值（重训后才有）
        pValue = valueLabel(row.strAutoValue.isEmpty() ? tr("自动（重训后显示）") : tr("自动 = %1").arg(row.strAutoValue), m_pSide);
    } else if (!bEditable) {  // 20261031 ZJH 不能进草稿
        pValue = valueLabel(row.varValue.toString(), m_pSide);   // 20261026 ZJH 不能改的键：只读
    } else if (row.spec.type == abi::ParamType::Enum) {          // 20261031 ZJH 枚举：下拉
        auto* pCombo = new QComboBox(m_pSide);                   // 20261031 ZJH 下拉编辑器
        installWheelGuard(pCombo);                               // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
        // 20261031 ZJH 逐项加：显示文字没写就用值本身
        for (int i = 0; i < row.spec.lstEnumValue.size(); ++i) pCombo->addItem(row.spec.lstEnumText.value(i, row.spec.lstEnumValue.at(i).toString()), row.spec.lstEnumValue.at(i));
        pCombo->setCurrentIndex(std::max(0, pCombo->findData(row.varValue)));  // 20261031 ZJH 选中此刻的值，找不到选第一项
        // 20261031 ZJH 用户选了一项：值变了才进草稿
        connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, strKey, pCombo, row](int) {
            if (row.varValue == pCombo->currentData()) return;   // 20261026 ZJH 没变不进草稿
            m_pCtl->setDraftModelParam(strKey, pCombo->currentData());         // 20261031 ZJH 新值进草稿
        });
        pValue = pCombo;  // 20261031 ZJH 第二格用下拉
    } else if (row.spec.type == abi::ParamType::Bool) {                        // 20261031 ZJH 布尔：勾选框
        auto* pCheck = new QCheckBox(m_pSide);  // 20261031 ZJH 勾选框
        pCheck->setChecked(row.varValue.toBool());  // 20261031 ZJH 勾上此刻的值
        // 20261031 ZJH 勾选一变就进草稿
        connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { m_pCtl->setDraftModelParam(strKey, b); });
        pValue = pCheck;                        // 20261031 ZJH 第二格用勾选框
    } else if (row.spec.type == abi::ParamType::Int) {  // 20261031 ZJH 整数：整数框
        auto* pSpin = new QSpinBox(m_pSide);    // 20261031 ZJH 整数框
        installWheelGuard(pSpin);               // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
        // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
        pSpin->setRange(row.spec.varMin.isValid() ? row.spec.varMin.toInt() : -1000000, row.spec.varMax.isValid() ? row.spec.varMax.toInt() : 1000000);
        pSpin->setValue(row.varValue.toInt());  // 20261031 ZJH 填上此刻的值
        if (!row.spec.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + row.spec.strSuffix);  // 20261031 ZJH 规格带单位就挂后缀
        // 20261031 ZJH 编辑完（回车或失焦）：值变了才进草稿
        connect(pSpin, &QSpinBox::editingFinished, this, [this, strKey, pSpin, row] {
            if (row.varValue.toInt() == pSpin->value()) return;   // 20261026 ZJH 没变不进草稿（失焦也会发）
            m_pCtl->setDraftModelParam(strKey, pSpin->value());   // 20261031 ZJH 新值进草稿
        });
        pValue = pSpin;  // 20261031 ZJH 第二格用整数框
    } else if (row.spec.type == abi::ParamType::Double) {         // 20261031 ZJH 小数：小数框
        auto* pSpin = new QDoubleSpinBox(m_pSide);  // 20261031 ZJH 小数框
        installWheelGuard(pSpin);                   // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
        pSpin->setDecimals(std::max(0, row.spec.nDecimals));  // 20261031 ZJH 小数位数取规格（不小于 0）
        // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
        pSpin->setRange(row.spec.varMin.isValid() ? row.spec.varMin.toDouble() : -1.0e6, row.spec.varMax.isValid() ? row.spec.varMax.toDouble() : 1.0e6);
        pSpin->setValue(row.varValue.toDouble());             // 20261031 ZJH 填上此刻的值
        if (!row.spec.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + row.spec.strSuffix);  // 20261031 ZJH 规格带单位就挂后缀
        // 20261031 ZJH 编辑完（回车或失焦）：值变了才进草稿
        connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strKey, pSpin, row] {
            if (std::abs(row.varValue.toDouble() - pSpin->value()) < 1e-12) return;   // 20261026 ZJH 没变不进草稿
            m_pCtl->setDraftModelParam(strKey, pSpin->value());                       // 20261031 ZJH 新值进草稿
        });
        pValue = pSpin;  // 20261031 ZJH 第二格用小数框
    } else {             // 20261031 ZJH 其余类型
        pValue = valueLabel(row.varValue.toString(), m_pSide);   // 20261026 ZJH 文字等：只读
    }
    pValue->setObjectName(QStringLiteral("tplModel_") + strKey);              // 20261031 ZJH 对象名带键（用例按名找）
    pValue->setToolTip(strTip);      // 20261031 ZJH 悬停说明
    pValue->setEnabled(!bBusy || qobject_cast<QLabel*>(pValue) != nullptr);   // 20261026 ZJH 忙时编辑器灰（标签照常）
    pGrid->addWidget(pValue, nRow, 1);  // 20261031 ZJH 第二格摆进网格
    if (pvecAdded) pvecAdded->push_back(pValue);   // 20261104 ZJH P3b：高级行的部件收下
    if (!row.bAutoCapable) return;   // 20261026 ZJH 没有自动档：没有勾
    // 20261026 ZJH 第三格：☑自动（手填时括号里给出自动值，灰字的那个数）
    auto* pAuto = new QCheckBox(row.bAuto || row.strAutoValue.isEmpty() ? tr("自动") : tr("自动（%1）").arg(row.strAutoValue), m_pSide);
    pAuto->setObjectName(QStringLiteral("tplAuto_") + strKey);  // 20261031 ZJH 对象名带键（用例按名找）
    pAuto->setChecked(row.bAuto);  // 20261031 ZJH 勾上此刻是不是自动
    pAuto->setToolTip(strTip);     // 20261031 ZJH 悬停说明
    pAuto->setEnabled(bEditable && !bBusy);                     // 20261031 ZJH 能进草稿且不忙才可点
    // 20261031 ZJH 勾选一变：值进草稿，右栏推到下一轮重建
    connect(pAuto, &QCheckBox::toggled, this, [this, row](bool bOn) {
        m_strSideSig.clear();   // 20261026 ZJH 评审 I1：不论草稿变没变都重建（勾的样子要按方案摆回去）
        m_pCtl->setDraftModelParam(row.strKey, autoToggleValue(row, bOn));   // 20261026 ZJH 勾上写 0、取消勾写读回值（进草稿）
        scheduleRefresh();      // 20261026 ZJH 草稿没变时控制器的 changed 也会来；没来也要重建
    });
    pGrid->addWidget(pAuto, nRow, 2);  // 20261031 ZJH 第三格摆进网格
    if (pvecAdded) pvecAdded->push_back(pAuto);   // 20261104 ZJH P3b：高级行的部件收下
}

// ---------------------------------------------------------------- 图与图上编辑

void TemplatePage::showImage() {
    if (!m_pCtl) return;              // 20261031 ZJH 没有控制器：不画
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目（20261104 ZJH P5-6：涂掩模不再铺静态底图，图照常随评估重画）
    // 20261031 ZJH 没选条目或还没取到图：画面清空
    if (!pE || !m_pCtl->image().IsInitialized()) {
        pView->clear();               // 20261031 ZJH 清掉画面
        m_pEffect->setEffect(TemplateEffect());   // 20261026 ZJH P2-t2：没图不画效果
        m_bRefContoursShown = false;              // 20261031 ZJH 没画参考轮廓
        m_nFoundMarks = 0;                        // 20261111 ZJH 没画「找到」标记
        m_nFoundCircles = 0;                      // 20261111 ZJH 也就没有圆
        return;                       // 20261031 ZJH 没东西可画
    }
    if (m_nLevelView > 0 && pE->eKind == TrainKind::Template) {   // 20261111 ZJH S3：看金字塔层：画参考图 + 那一层轮廓（不是评估结果）
        showLevelView();
        if (m_nLevelView > 0) return;   // 20261111 ZJH 画成了就到此为止；读不出参考图时 showLevelView 已退回平常（m_nLevelView 清零）并重画过
    }
    RecordView v = m_pCtl->lastEval().view;        // 20261031 ZJH 先拿线上版本在这张图上的评估结果
    if (!m_pCtl->lastEval().bRan || !v.pFrame) {   // 20261011 ZJH 没有评估结果（未训练 / 还在跑）：只画图
        v = RecordView();  // 20261031 ZJH 换成空的显示数据
        v.strStation = pE->strStation;             // 20261031 ZJH 记下工位名
        v.bHasFrame = true;                        // 20261031 ZJH 标明带图
        auto pFrame = std::make_shared<abi::Frame>();  // 20261031 ZJH 新建一帧来装这张图
        pFrame->hoImage = m_pCtl->image();             // 20261031 ZJH 帧里放控制器取到的那张图
        v.pFrame = pFrame;  // 20261031 ZJH 显示数据挂上这一帧
    }
    // 20261026 ZJH P2-t2（D-p）：这一帧没找到——线上模型的轮廓按参考位置画红（看得出该在哪、差多少）；找到时插件自己按分数着色画
    m_bRefContoursShown = false;
    // 20261031 ZJH 评估跑过、没找到、有显示包：补上参考轮廓
    if (m_pCtl->lastEval().bRan && !m_pCtl->lastEval().bFound && v.pDisplay) {
        const QVector<abi::OverlayItem> vecRef = m_pCtl->referenceContours();  // 20261031 ZJH 线上模型摆在参考位置的轮廓
        if (!vecRef.isEmpty()) {  // 20261031 ZJH 有轮廓才补
            auto pPack = std::make_shared<vision::DisplayPack>(*v.pDisplay);   // 20261026 ZJH 拷一份再补（评估结果那份不动）
            pPack->overlays += vecRef;  // 20261031 ZJH 参考轮廓追加到叠加项末尾
            v.pDisplay = pPack;         // 20261031 ZJH 显示数据换成补过的这份
            m_bRefContoursShown = true;  // 20261031 ZJH 记下画着参考轮廓（用例读）
        }
    }
    // 20261106 ZJH 现场简化 P1b：图上别处也能匹配——在那几处补红圈和分数（看得出照这样上线会抓到哪）
    if (!m_pCtl->lastEval().vecOthers.isEmpty()) {
        const QVector<abi::OverlayItem> vecMarks = otherMatchMarks(m_pCtl->lastEval().vecOthers, m_pCtl->displayRoi(), pE->strNode);
        auto pPack = v.pDisplay ? std::make_shared<vision::DisplayPack>(*v.pDisplay) : std::make_shared<vision::DisplayPack>();   // 20261106 ZJH 拷一份再补
        pPack->overlays += vecMarks;
        v.pDisplay = pPack;
    }
    // 20261111 ZJH 用户 11-11：节点要找多个时，过门限的每个实例补一行正常色的「找到 #序号 分数」（预期内的结果；与上面的红圈警告相反；圆已按用户要求去掉）
    m_nFoundMarks = 0;   // 20261111 ZJH 先清（用例读）
    m_nFoundCircles = 0; // 20261111 ZJH 先清（用例读）
    if (!m_pCtl->lastEval().vecFound.isEmpty()) {
        const QVector<abi::OverlayItem> vecFoundMarks = foundMatchMarks(m_pCtl->lastEval().vecFound, m_pCtl->displayRoi(), pE->strNode);
        for (const abi::OverlayItem& it : vecFoundMarks) if (it.kind == abi::OverlayKind::Circle) ++m_nFoundCircles;   // 20261111 ZJH 数一数标记里的圆（用例读）
        auto pPack = v.pDisplay ? std::make_shared<vision::DisplayPack>(*v.pDisplay) : std::make_shared<vision::DisplayPack>();   // 20261111 ZJH 拷一份再补（评估结果那份不动）
        pPack->overlays += vecFoundMarks;   // 20261111 ZJH 标记追加到叠加项末尾
        v.pDisplay = pPack;                 // 20261111 ZJH 显示数据换成补过的这份
        m_nFoundMarks = static_cast<int>(m_pCtl->lastEval().vecFound.size());   // 20261111 ZJH 记下补了几处（用例读）
    }
    // 20261104 ZJH P5-6 涂掩模时补上模型框一圈（框手柄这时收着；框外的掩模不起作用，要看得见模型在哪）
    if (m_bPainting) {
        const QVector<abi::OverlayItem> vecBox = modelBoxOutline(m_pCtl->displayRoi(), pE->strNode);
        if (!vecBox.isEmpty()) {
            auto pPack = v.pDisplay ? std::make_shared<vision::DisplayPack>(*v.pDisplay) : std::make_shared<vision::DisplayPack>();   // 20261104 ZJH 拷一份再补
            pPack->overlays += vecBox;
            v.pDisplay = pPack;
        }
    }
    // 20261110 ZJH 用户 11-10「测试时搜索成功或者失败都不要显示自己绘制的 ROI，只显示找到的线或者模型轮廓」：
    // 算子把自己的搜索框 / 扫描框按「信息色的矩形 / 圆」放进叠加（rectOverlay 等）——测试显示里去掉这些，留下找到的线、点、轮廓与读数
    // 还没框过的几何定位（拖框态）同样去掉：那一圈是规格缺省的框，不是人画的，摆在图上只会误导
    if ((m_pCtl->testView() || (pE->eKind == TrainKind::Locator && m_pCtl->boxMissing())) && v.pDisplay) {
        auto pPack = std::make_shared<vision::DisplayPack>(*v.pDisplay);   // 拷一份再筛（评估结果那份不动）
        QVector<abi::OverlayItem> vecKeep;
        for (const abi::OverlayItem& it : std::as_const(pPack->overlays)) {
            const bool bBox = it.color == abi::OverlayColor::Info && (it.kind == abi::OverlayKind::Rect || it.kind == abi::OverlayKind::Circle);
            if (!bBox) vecKeep.push_back(it);
        }
        pPack->overlays = vecKeep;
        v.pDisplay = pPack;
    }
    // 20261111 ZJH S2 修（评审重要 1）：穴位圈 / 号码 / 空穴 / 穴位外标记就在上面评估结果的叠加里（评估跑的是真实参数、眼前这张图），不再另补一份
    m_pStrip->showRecord(v, pE->strNode);            // 20261031 ZJH 预览条按这个节点画图与叠加
    refreshCharts();                                 // 20261110 ZJH 大图下面的卡尺波形 / 幅值曲线跟着这一轮
    m_pEffect->setEffect(m_pCtl->currentEffect());   // 20261026 ZJH P2-t2：效果条跟着这一轮
    refreshRegionOverlay();   // 20261104 ZJH P5-6 掩模（不关注红）与负区域（不关注但计分黄）两层一起画（草稿的，否则线上的）
    // 20261106 ZJH 现场简化 P2：定位点一直画着（草稿里设过的，否则线上那个）——看得见找到 Mark 时报的是哪一点
    double dOriginRow = 0.0, dOriginCol = 0.0;
    const bool bOrigin = m_pCtl->currentOriginPoint(&dOriginRow, &dOriginCol);
    pView->setPickMarker(bOrigin, dOriginRow, dOriginCol);
}

// 20261110 ZJH 用户 11-10「没有卡尺曲线图，检测工位是有的」（又一回「撤窗口时功能要搬全」）：大图下面的卡尺波形 / 幅值曲线——
// 与检测工位同一个部件、同一份数据（评估带回的 mapChart），露一个收另一个；没有数据都收起
void TemplatePage::refreshCharts() {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 选中的条目
    const QVariantMap mapChart = pE && m_pCtl->lastEval().bRan ? m_pCtl->lastEval().mapChart : QVariantMap();   // 这一轮的曲线数据
    const QVariantMap mapWave = mapChart.value(QStringLiteral("wave")).toMap();   // 卡尺波形
    if (!mapWave.isEmpty()) {
        m_pStrip->showWave(mapWave, pE->strNode);   // 顶上一行写工具名（幅值曲线随之收起）
        return;
    }
    m_pStrip->hideWave();
    const QVariantList lstProfile = mapChart.value(QStringLiteral("profile")).toList();   // 幅值曲线（拟合直线：N 条叠画）
    if (lstProfile.isEmpty()) {
        m_pStrip->hideProfile();
        return;
    }
    // 结果表里的一列数换成 double 数组
    const auto fnDoubles = [](const QVariantList& lst) {
        QVector<double> vec;
        vec.reserve(lst.size());
        for (const QVariant& v : lst) vec.push_back(v.toDouble());
        return vec;
    };
    const QVariantList lstLen = mapChart.value(QStringLiteral("profileLen")).toList();   // 每条剖面多长（没有 = 一条）
    const QVariant varThr = m_pCtl->onlineModel().value(QStringLiteral("threshold"));    // 阈值线摆在工具此刻的阈值上
    m_pStrip->showProfile(fnDoubles(lstProfile), fnDoubles(mapChart.value(QStringLiteral("edgePos")).toList()),
                          fnDoubles(mapChart.value(QStringLiteral("edgeAmp")).toList()), lstLen.isEmpty() ? 0 : lstLen.first().toInt(),
                          varThr.isValid() ? varThr.toDouble() : 20.0, -1, false);
}

// 20261031 ZJH 选中条目的模型框形状，没有控制器按 rect1
QString TemplatePage::roiShapeOf() const { return m_pCtl ? m_pCtl->currentRoiShape() : QStringLiteral("rect1"); }

// 20261031 ZJH 按当前工具进 / 出图上编辑：模型框挂手柄或拖框，掩模 / 负区域开会话，原点 / 擦边收起手柄
void TemplatePage::applyTool() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不动
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    const bool bModel = pE && pE->eKind == TrainKind::Template;   // 20261102 ZJH 只有模板类能图上编辑
    const bool bLoc = pE && pE->eKind == TrainKind::Locator;      // 20261105 ZJH P6-2 几何定位：只有搜索框
    if (bLoc && m_pCtl->tool() != TplTool::Box) m_pCtl->setTool(TplTool::Box);   // 20261105 ZJH 从别的条目带过来的掩模 / 原点工具：换回框
    // 20261106 ZJH 现场简化 P1c：从别的条目带过来的搜索框工具，这种工具没有搜索框：换回模型框
    if (bModel && m_pCtl->tool() == TplTool::Search && !m_pCtl->searchBoxCapable()) m_pCtl->setTool(TplTool::Box);
    // 20261021 ZJH Q16b-P3：取样开着但条目换了 / 工具换了 / 忙了 / 没图了：先收掉取样
    if (m_bTouch && (!touchable() || !pE || pE->key() != m_strTouchKey)) endTouch();
    // 20261104 ZJH P5-6 评审 4：训练中正在涂掩模——涂抹留着（训练中按撤销被拒后作用域守卫会走到这里，原来把涂抹整个收了）
    if (m_bPainting && bModel && m_pCtl->busy() && m_pCtl->tool() == TplTool::Mask && m_pCtl->image().IsInitialized() && isVisible()) {
        syncCenter();        // 20261104 ZJH 按钮跟上
        return;
    }
    // 20261031 ZJH 不能编辑、忙、没图或页面藏着：图上编辑全收起
    // 20261109 ZJH 对位 Mark 工具链（评审重要 2）：几何运算 / Mark 取数没有框——同不能编辑，不进拖框态（拖了也没处写）
    const bool bLocNoBox = bLoc && m_pCtl->locatorRois().isEmpty();
    // 20261110 ZJH 用户 11-10「测试时不要显示自己绘制的 ROI」：测试显示里手柄 / 拖框全收起（点工具按钮回来）
    // 20261111 ZJH S3：看金字塔层时手柄 / 拖框全收起（只读查看：画面是参考图 + 那一层轮廓，坐标与眼前这张图无关）
    if ((!bModel && !bLoc) || bLocNoBox || m_pCtl->testView() || m_nLevelView > 0 || m_pCtl->busy() || !m_pCtl->image().IsInitialized() || !isVisible()) {
        endRoiUi();  // 20261031 ZJH 收起模型框手柄
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        syncCenter();        // 20261031 ZJH 按钮跟上
        return;              // 20261031 ZJH 不进任何图上编辑
    }
    // 20261031 ZJH 按当前工具分派
    switch (m_pCtl->tool()) {
    case TplTool::Box: {       // 20261031 ZJH 模型框工具
        endRegionSession();    // 20261031 ZJH 区域会话收掉
        if (m_bTouch) break;   // 20261021 ZJH Q16b-P3：取样开着不挂手柄（视图的取样与 ROI 编辑互斥）
        HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
        // 20261011 ZJH 手柄已挂在这一条上：不重挂（会丢掉正在拖的状态）；20261105 ZJH P6-2 几何定位还要是同一个框
        // 20261110 ZJH Mark 工具链走查：还要是同一个基准（评估带回新基准后图上的框位置变了，手柄要跟过去）
        if (m_strRoiKey == pE->key() && pView->roiEditing() && m_strRoiHung == m_pCtl->locatorRoi() && m_nRoiHungBase == m_pCtl->locatorBaseSerial()) break;
        endRoiUi();            // 20261031 ZJH 收起旧的手柄 / 拖框
        m_strRoiHung = m_pCtl->locatorRoi();   // 20261105 ZJH P6-2 这回挂在哪个框上（不是几何定位为空）
        m_nRoiHungBase = m_pCtl->locatorBaseSerial();   // 20261110 ZJH 这回按哪一代基准摆的
        const QVariantMap roi = m_pCtl->displayRoi();                 // 20261031 ZJH 该画的框：草稿里的，否则线上的
        // 20261102 ZJH P3-1（用户 11-01 现场走查第 6 条）：没训练过、草稿里也没拖过框——线上那个只是规格缺省值（左上角小红点），
        // 训练也不认它：同「还没有框」直接进拖框态，等同自动点了「重新框」
        if (roi.isEmpty() || m_pCtl->boxMissing()) {   // 20261031 ZJH 还没有框（20261102 ZJH 或只有缺省框）
            pView->beginRoiDraw(roiShapeOf());   // 20261011 ZJH 还没有框：直接拖一个
            m_strRoiKey = pE->key() + QStringLiteral("#draw");        // 20261031 ZJH 记成画框态（键带「#draw」后缀）
        } else {  // 20261031 ZJH 有框：挂手柄编辑
            pView->setRoiLiveReport(true);       // 20261011 ZJH 停住 / 松手即报（进草稿）
            pView->beginRoiEdit(roiShapeOf(), roi);                   // 20261031 ZJH 按形状挂手柄，初值是这个框
            m_strRoiKey = pE->key();             // 20261031 ZJH 记下手柄挂在这一条上
        }
        break;
    }
    case TplTool::Search: {    // 20261106 ZJH 现场简化 P1c：搜索框——有框挂手柄（停住即生效），没框直接拖一个
        endRegionSession();    // 20261106 ZJH 区域会话收掉
        if (m_bTouch) break;   // 20261106 ZJH 取样开着不挂手柄（同模型框）
        HalconView* pView = m_pStrip->view();            // 20261106 ZJH 本页的大图视图
        const QVariantMap roi = m_pCtl->searchBox();     // 20261106 ZJH 线上那个搜索框（空 = 整幅图）
        if (!roi.isEmpty() && m_strRoiKey == pE->key() + QStringLiteral("#search") && pView->roiEditing()) break;   // 20261106 ZJH 已挂在这个框上：不重挂
        endRoiUi();                                      // 20261106 ZJH 收起旧的手柄 / 拖框
        if (roi.isEmpty()) {                             // 20261106 ZJH 还没有框：直接拖一个（轴对齐矩形）
            pView->beginRoiDraw(QStringLiteral("rect1"));
            m_strRoiKey = pE->key() + QStringLiteral("#sdraw");
        } else {                                         // 20261106 ZJH 有框：挂手柄
            pView->setRoiLiveReport(true);               // 20261106 ZJH 停住 / 松手即报
            pView->beginRoiEdit(QStringLiteral("rect1"), roi);
            m_strRoiKey = pE->key() + QStringLiteral("#search");
        }
        break;
    }
    case TplTool::Mask:        // 20261031 ZJH 掩模工具
    case TplTool::Clutter: {   // 20261104 ZJH P5-6 负区域并进掩模工具：进来就是掩模、颜色预选「不关注但计分」
        if (!m_bPainting) endRoiUi();   // 20261104 ZJH 还没在涂：先收起模型框手柄（涂着时手柄 / 拖框归涂抹，别收）
        beginRegionSession(m_pCtl->tool() == TplTool::Clutter ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask);
        break;
    }
    case TplTool::Origin:  // 20261031 ZJH 原点工具
    case TplTool::Erase:   // 20261026 ZJH P2-t5：擦边同原点——单击（手柄收起视图才发 pixelClicked）
        endRoiUi();   // 20261011 ZJH 编辑手柄挂着时视图不发 pixelClicked
        endRegionSession();  // 20261031 ZJH 区域会话收掉
        break;
    }
    syncCenter();            // 20261031 ZJH 按钮与状态行跟上
}

// 20261031 ZJH 撤销时先问页面：点了「重新框」还没拖出来就退出画框态，交回真表示这一下归页面
bool TemplatePage::cancelRoiDrawForUndo() {
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    // 20261025 ZJH 没在画（手柄挂着时改动停住就进了草稿，那一步撤销栈里有）、或一个框都没有（没框时框工具本来就是画框态，
    // 退了也会马上重进——再按撤销永远落不到栈上）：不归这里
    // 20261102 ZJH P3-1：只有缺省框（没训练、草稿没框）同「一个框都没有」——框工具在它上面本来就是画框态，不归这里
    if (!pView->roiDrawing() || !m_pCtl || m_pCtl->displayRoi().isEmpty() || m_pCtl->boxMissing()) return false;
    pView->cancelRoiDraw();                   // 20261025 ZJH 还没拖出来：退出画框态（什么都没改）
    m_strRoiKey.clear();                      // 20261025 ZJH 手柄要重挂
    applyTool();                              // 20261025 ZJH 手柄按草稿 / 线上那份重挂
    return true;                              // 20261025 ZJH 这一下归页面了
}

// 20261104 ZJH P5-6 在涂抹时：颜色是「不关注但计分」报负区域，其余报掩模；没在涂 = 没有（运行窗口 / 用例读）
RegionEditSession::Kind TemplatePage::regionSessionKind() const {
    if (!m_bPainting) return RegionEditSession::Kind::None;   // 20261104 ZJH 没在涂
    return m_eMaskColor == MaskColor::Score ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask;   // 20261104 ZJH 按此刻的颜色
}

// 20261104 ZJH P5-6 在涂抹、手上又没有没交出去的（逐点画了一半的多边形、等落点的粘贴）：撤销放行到撤销栈（涂好的每一笔都在栈里）
bool TemplatePage::regionSessionEmpty() const {
    if (!m_bPainting) return false;                 // 20261104 ZJH 没在涂：不归这里（同原来「会话没开」）
    const HalconView* pView = m_pStrip->view();     // 20261104 ZJH 本页的大图视图
    const bool bPolygon = pView->polygonDrawing() && pView->polygonVertexCount() > 0;   // 20261104 ZJH 多边形放了顶点还没闭合
    return !bPolygon && !pView->stamping();         // 20261104 ZJH 两样都没有 = 手上是空的
}

// 20261104 ZJH P5-6 撤销时：撤掉逐点画的多边形最后一个顶点、或退出粘贴落点；手上没有这两样交回假（交给撤销栈）
bool TemplatePage::undoStroke() {
    if (!m_bPainting) return false;               // 20261104 ZJH 没在涂：不归这里
    HalconView* pView = m_pStrip->view();         // 20261104 ZJH 本页的大图视图
    if (pView->stamping()) {                      // 20261104 ZJH 等落点的粘贴：退出，回到此刻的画法
        armMaskPaint();                           // 20261104 ZJH 收掉落点、按画法重装
        syncMaskBar();                            // 20261104 ZJH 说明跟上
        return true;                              // 20261104 ZJH 这一下归页面
    }
    // 20261104 ZJH 逐点画的多边形：撤一个顶点（撤光了还在画多边形，再按撤销就落到栈上）
    if (pView->polygonDrawing() && pView->polygonVertexCount() > 0 && pView->popPolygonVertex()) {
        syncMaskBar();                            // 20261104 ZJH 说明跟上
        return true;                              // 20261104 ZJH 这一下归页面
    }
    return false;                                 // 20261104 ZJH 手上没有没交出去的
}

// 20261104 ZJH P5-6 撤销放行到栈之前：收起最近一笔的手柄与选区（撤掉的可能正是它；撤完 reapplyToolAfterUndo 按画法重装）
void TemplatePage::closeRegionSessionForUndo() {
    if (m_bPainting) disarmMaskTransient();       // 20261104 ZJH 涂好的都在草稿里，这里只收图上的交互
}

// 20261031 ZJH 撤 / 重做之后：手柄、会话、叠加按新状态重来
void TemplatePage::reapplyToolAfterUndo() {
    m_strRoiKey.clear();   // 20261025 ZJH 手柄按此刻的草稿 / 线上那份重挂
    // 20261104 ZJH P5-6 在涂抹：最近一笔的手柄、选区作废（底下的两层换了，再拖手柄会按旧的重涂），按画法重装
    if (m_bPainting) armMaskPaint();
    applyTool();           // 20261025 ZJH 按工具重进图上编辑（涂抹开着就留着）
    showImage();           // 20261025 ZJH 两层叠加与原点标记重画
}

// 20261031 ZJH 收起模型框手柄与拖框（区域会话里挂着的笔不动）
void TemplatePage::endRoiUi() {
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    if (pView->roiDrawing()) pView->cancelRoiDraw();  // 20261031 ZJH 正在拖新框：取消
    if (pView->roiEditing() && !m_bPainting) pView->endRoiEdit(false);  // 20261031 ZJH 挂着模型框手柄（不是涂抹的笔）：收起不提交
    pView->setRoiLiveReport(false);                   // 20261031 ZJH 关掉停住即报
    m_strRoiKey.clear();  // 20261031 ZJH 手柄不再挂在任何条目上
}

// ============================================================================
// 20261104 ZJH P5-6 掩模涂抹（用户 11-04「掩膜功能不好用，搜索 visionpro 的掩膜功能和操作进行修改」）：照 VisionPro Image Mask Editor——
// 颜色三选一：不关注（红，= 掩模，不参与建模）、不关注但计分（黄，= 负区域，有边缘压低分数）、关注（擦掉两层）；
// 画法五选一：画笔 / 矩形 / 椭圆 / 多边形（逐点）/ 选区（复制、剪切、粘贴）；按住拖就涂，松手那一笔直接进草稿、记一步撤销、调机马上重训；
// 最近一个矩形 / 椭圆 / 多边形留着手柄可再调（同一步撤销），在它外面按下接着画下一个；右键 / 中键拖动平移
// 原来的「新图形 → 拖好 → 加入 / 擦除 → 完成」区域会话撤了：画一笔要点四下，画完不点「完成」全丢
// ============================================================================

namespace {
// 20261104 ZJH 颜色的名字（撤销步、提示里用）
QString maskColorName(MaskColor eColor) {
    switch (eColor) {
    case MaskColor::DontCare: return QCoreApplication::translate("quartz::ui::TemplatePage", "不关注");
    case MaskColor::Score:    return QCoreApplication::translate("quartz::ui::TemplatePage", "不关注但计分");
    case MaskColor::Care:     break;
    }
    return QCoreApplication::translate("quartz::ui::TemplatePage", "关注");   // 20261104 ZJH 关注 = 擦
}
// 20261104 ZJH 涂一笔的撤销步名
QString maskStrokeStep(MaskColor eColor) {
    if (eColor == MaskColor::Care) return QCoreApplication::translate("quartz::ui::TemplatePage", "掩模擦一笔（关注）");
    return QCoreApplication::translate("quartz::ui::TemplatePage", "掩模涂一笔「%1」").arg(maskColorName(eColor));
}
}   // namespace

// 20261104 ZJH P5-6 进涂抹：涂抹条露出、按画法装好图上交互；已在涂只认颜色（工作台「编辑负区域」进来预选黄）
void TemplatePage::beginRegionSession(RegionEditSession::Kind eKind) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;    // 20261031 ZJH 选中的条目（没有控制器时为空）
    if (!pE || !m_pCtl->image().IsInitialized()) return;               // 20261031 ZJH 没选中或没图：不开
    if (eKind == RegionEditSession::Kind::Clutter) {                   // 20261104 ZJH 按负区域进来
        if (m_pCtl->clutterCapable()) m_eMaskColor = MaskColor::Score;  // 20261104 ZJH 颜色选「不关注但计分」
        m_pCtl->setTool(TplTool::Mask);                                // 20261104 ZJH 工具记成掩模（负区域那颗不露）
    }
    if (!m_bPainting) {               // 20261104 ZJH 还没在涂：装上
        m_bPainting = true;           // 20261104 ZJH 记下在涂
        m_pCtl->setMaskSession(true);   // 20261104 ZJH P5-6b 开涂抹段：每笔先预览，停手 / 离开才正式训、只留一版
        m_pMaskEsc->setEnabled(true);   // 20261104 ZJH Esc 归涂抹
        armMaskPaint();               // 20261104 ZJH 按画法装好图上交互
        showImage();                  // 20261104 ZJH 模型框一圈画上
    }
    syncMaskBar();                    // 20261104 ZJH 涂抹条跟上（颜色这一条涂不了就换一个能涂的）
}

// 20261104 ZJH P5-6 出涂抹：涂过的都已在草稿里；收起手柄 / 拖框 / 逐点画 / 粘贴落点，涂抹条藏起
void TemplatePage::endRegionSession() {
    if (!m_bPainting) return;         // 20261104 ZJH 没在涂：不动
    disarmMaskTransient();            // 20261104 ZJH 图上的交互全收（不交：停住时已进草稿）
    m_bPainting = false;              // 20261104 ZJH 记下不在涂
    if (m_pCtl) m_pCtl->setMaskSession(false);   // 20261104 ZJH P5-6b 关涂抹段：有没正式训的笔就马上训一次（这一段只留这一版）
    m_pMaskEsc->setEnabled(false);    // 20261104 ZJH Esc 还回去
    syncMaskBar();                    // 20261104 ZJH 涂抹条藏起
    showImage();                      // 20261104 ZJH 模型框那一圈去掉（两层照常画）
}

// 20261104 ZJH P5-6 两层叠加重画：掩模 = 不关注（红）、负区域 = 不关注但计分（黄）；各自草稿的，否则线上的
void TemplatePage::refreshRegionOverlay() {
    if (!m_pCtl) return;                       // 20261104 ZJH 没有控制器：不画
    HalconView* pView = m_pStrip->view();      // 20261104 ZJH 本页的大图视图
    HalconCpp::HRegion hoMask;                 // 20261104 ZJH 掩模层
    HalconCpp::HRegion hoClutter;              // 20261104 ZJH 负区域层
    if (m_pCtl->currentMaskRegion(&hoMask)) pView->setEditRegion(hoMask, maskFillColor(MaskColor::DontCare));   // 20261104 ZJH 有就铺红
    else pView->clearEditRegion();             // 20261104 ZJH 没有就清
    if (m_pCtl->currentClutterRegion(&hoClutter)) pView->setSecondEditRegion(hoClutter, maskFillColor(MaskColor::Score));   // 20261104 ZJH 有就铺黄
    else pView->clearSecondEditRegion();       // 20261104 ZJH 没有就清
}

// 20261104 ZJH P5-6 叠加色（半透明 0x80，底下的零件看得见）：不关注 = 叠加红、不关注但计分 = 叠加黄（同 VisionPro 的两色）
QString TemplatePage::maskFillColor(MaskColor eColor) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261104 ZJH 图像叠加令牌（两套主题同值）
    return (eColor == MaskColor::Score ? t.colorOverlayWarn : t.colorOverlayNg).name() + QStringLiteral("80");
}

// 20261104 ZJH P5-6 涂抹条：两行（颜色 / 笔宽 / 全部设为当前颜色；画法 / 复制 / 剪切 / 粘贴）+ 一句说明；掩模工具开着才露
void TemplatePage::buildMaskBar(QVBoxLayout* pCenterLay) {
    m_pMaskBar = new QWidget(this);                           // 20261104 ZJH 涂抹条（摆进中栏时换父）
    m_pMaskBar->setObjectName(QStringLiteral("tplMaskBar"));  // 20261104 ZJH 用例按名字找
    auto* pV = new QVBoxLayout(m_pMaskBar);                   // 20261104 ZJH 两行加一句说明竖排
    pV->setContentsMargins(0, 0, 0, 0);                       // 20261104 ZJH 不留边（中栏自己有边距）
    pV->setSpacing(uiTokens().nSpace1);                       // 20261104 ZJH 行距取最小刻度
    auto* pRowA = new QHBoxLayout();                          // 20261104 ZJH 第一行：颜色、笔宽、全部设为当前颜色
    auto* pRowB = new QHBoxLayout();                          // 20261104 ZJH 第二行：画法、复制 / 剪切 / 粘贴
    pRowA->setSpacing(uiTokens().nSpace1);
    pRowB->setSpacing(uiTokens().nSpace1);
    pV->addLayout(pRowA);
    pV->addLayout(pRowB);
    // ---- 颜色三颗（按钮上一个色块）
    m_pMaskColors = new QButtonGroup(this);                   // 20261104 ZJH 颜色互斥
    m_pMaskColors->setExclusive(true);
    const ThemeTokens& t = Theme::instance().tokens();        // 20261104 ZJH 色块取叠加令牌
    struct ColorSpec {
        MaskColor eColor;      // 20261104 ZJH 哪一色
        const char* pszName;   // 20261104 ZJH 对象名
        QString strText;       // 20261104 ZJH 按钮字
        QString strTip;        // 20261104 ZJH 悬停说明
        QColor color;          // 20261104 ZJH 色块颜色
        bool bFill;            // 20261104 ZJH 色块填不填
    };
    const ColorSpec arrColors[] = {
        {MaskColor::DontCare, "tplMaskColor:dontcare", tr("不关注"),
         tr("不关注（红）：这里的边缘不参与建模、也不计分——挡住会变的字符、反光、毛刺"), t.colorOverlayNg, true},
        {MaskColor::Score, "tplMaskColor:score", tr("不关注但计分"),
         tr("不关注但计分（黄）：不参与建模，但运行时这里出现边缘会压低匹配分数——防止认到相似的件上（原来的「负区域」）"), t.colorOverlayWarn, true},
        {MaskColor::Care, "tplMaskColor:care", tr("关注"), tr("关注：擦掉红 / 黄，这里回到正常参与建模"), QColor(), false},
    };
    pRowA->addWidget(new QLabel(tr("颜色"), m_pMaskBar));     // 20261104 ZJH 行首字样
    for (const ColorSpec& c : arrColors) {                    // 20261104 ZJH 逐颗建
        auto* p = new QPushButton(maskSwatch(c.color, c.bFill, devicePixelRatioF()), c.strText, m_pMaskBar);
        p->setCheckable(true);                                // 20261104 ZJH 可按下
        p->setObjectName(QLatin1String(c.pszName));           // 20261104 ZJH 对象名
        p->setToolTip(c.strTip);                              // 20261104 ZJH 悬停说全
        m_pMaskColors->addButton(p, static_cast<int>(c.eColor));   // 20261104 ZJH 编号 = 颜色
        pRowA->addWidget(p);
    }
    // 20261104 ZJH 换颜色：只记下（下一笔按它涂；最近一笔的手柄照旧按它自己的颜色再调）
    connect(m_pMaskColors, &QButtonGroup::idClicked, this, [this](int nId) {
        m_eMaskColor = static_cast<MaskColor>(nId);   // 20261104 ZJH 记下
        syncMaskBar();                                // 20261104 ZJH 说明跟上
    });
    // ---- 笔宽
    pRowA->addSpacing(uiTokens().nSpace3);                    // 20261104 ZJH 与颜色隔开
    pRowA->addWidget(new QLabel(tr("笔宽"), m_pMaskBar));
    m_pBrushSpin = new QSpinBox(m_pMaskBar);                  // 20261104 ZJH 画笔直径（图像像素）
    installWheelGuard(m_pBrushSpin);                          // 20261112 ZJH 走查修复二评审建议 8：没焦点不吃滚轮
    m_pBrushSpin->setObjectName(QStringLiteral("tplMaskBrush"));
    m_pBrushSpin->setRange(1, 500);                           // 20261104 ZJH 1～500 px（20 MP 图上 500 px 一笔也够宽）
    m_pBrushSpin->setSuffix(tr(" px"));
    m_pBrushSpin->setValue(m_nBrushPx);
    m_pBrushSpin->setToolTip(tr("画笔的直径（图像像素）"));
    // 20261104 ZJH 改笔宽：画笔装着就按新笔宽重装（笔尖圆当场跟上）
    connect(m_pBrushSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int nPx) {
        m_nBrushPx = nPx;                                                 // 20261104 ZJH 记下
        if (m_bPainting && m_eMaskMode == MaskMode::Brush) armMaskPaint();   // 20261104 ZJH 重装画笔
    });
    pRowA->addWidget(m_pBrushSpin);
    m_pBtnFillAll = new QPushButton(tr("全部设为当前颜色"), m_pMaskBar);   // 20261104 ZJH VisionPro 的 Erase All
    m_pBtnFillAll->setObjectName(QStringLiteral("tplMaskFillAll"));
    m_pBtnFillAll->setToolTip(tr("整张图涂成当前颜色（选「关注」= 红黄全部清掉）；能撤销"));
    connect(m_pBtnFillAll, &QPushButton::clicked, this, [this] { pressMaskFillAll(); });
    pRowA->addSpacing(uiTokens().nSpace3);
    pRowA->addWidget(m_pBtnFillAll);
    pRowA->addStretch(1);                                     // 20261104 ZJH 靠左
    // ---- 画法五颗
    m_pMaskModes = new QButtonGroup(this);                    // 20261104 ZJH 画法互斥
    m_pMaskModes->setExclusive(true);
    struct ModeSpec {
        MaskMode eMode;        // 20261104 ZJH 哪一种
        const char* pszName;   // 20261104 ZJH 对象名
        QString strText;       // 20261104 ZJH 按钮字
        QString strTip;        // 20261104 ZJH 悬停说明
    };
    const ModeSpec arrModes[] = {
        {MaskMode::Brush, "tplMaskMode:brush", tr("画笔"), tr("按住拖就涂，笔宽在上一行改")},
        {MaskMode::Rect, "tplMaskMode:rect", tr("矩形"), tr("按住拖出一个矩形就涂上；拖手柄可再调，在它外面按下画下一个")},
        {MaskMode::Ellipse, "tplMaskMode:ellipse", tr("椭圆"), tr("从中心按住往外拖就涂上；拖手柄可再调，在它外面按下画下一个")},
        {MaskMode::Polygon, "tplMaskMode:polygon", tr("多边形"), tr("逐点单击放顶点，双击闭合就涂上；Ctrl+Z 撤一个顶点，Esc 放弃")},
        {MaskMode::Select, "tplMaskMode:select", tr("选区"), tr("拖出一块，再点「复制」或「剪切」；「粘贴」后单击落点")},
    };
    pRowB->addWidget(new QLabel(tr("画法"), m_pMaskBar));     // 20261104 ZJH 行首字样
    for (const ModeSpec& m : arrModes) {                      // 20261104 ZJH 逐颗建
        auto* p = new QPushButton(m.strText, m_pMaskBar);
        p->setCheckable(true);
        p->setObjectName(QLatin1String(m.pszName));
        p->setToolTip(m.strTip);
        m_pMaskModes->addButton(p, static_cast<int>(m.eMode));   // 20261104 ZJH 编号 = 画法
        pRowB->addWidget(p);
    }
    // 20261104 ZJH 换画法：图上交互按新画法重装（最近一笔的手柄、选区收起）
    connect(m_pMaskModes, &QButtonGroup::idClicked, this, [this](int nId) {
        m_eMaskMode = static_cast<MaskMode>(nId);   // 20261104 ZJH 记下
        if (m_bPainting) armMaskPaint();            // 20261104 ZJH 重装
        syncMaskBar();                              // 20261104 ZJH 按钮与说明跟上
    });
    // ---- 复制 / 剪切 / 粘贴
    pRowB->addSpacing(uiTokens().nSpace3);
    m_pBtnCopy = new QPushButton(tr("复制"), m_pMaskBar);
    m_pBtnCopy->setObjectName(QStringLiteral("tplMaskCopy"));
    m_pBtnCopy->setToolTip(tr("复制选区里的红 / 黄（先用「选区」框一块）"));
    m_pBtnCut = new QPushButton(tr("剪切"), m_pMaskBar);
    m_pBtnCut->setObjectName(QStringLiteral("tplMaskCut"));
    m_pBtnCut->setToolTip(tr("复制选区，再把选区擦成「关注」；能撤销"));
    m_pBtnPaste = new QPushButton(tr("粘贴"), m_pMaskBar);
    m_pBtnPaste->setObjectName(QStringLiteral("tplMaskPaste"));
    m_pBtnPaste->setToolTip(tr("把复制的那一块贴到图上：单击落点（块的左上角），块里按块重涂；能撤销"));
    connect(m_pBtnCopy, &QPushButton::clicked, this, [this] { pressMaskCopy(); });
    connect(m_pBtnCut, &QPushButton::clicked, this, [this] { pressMaskCut(); });
    connect(m_pBtnPaste, &QPushButton::clicked, this, [this] { pressMaskPaste(); });
    pRowB->addWidget(m_pBtnCopy);
    pRowB->addWidget(m_pBtnCut);
    pRowB->addWidget(m_pBtnPaste);
    pRowB->addStretch(1);                                     // 20261104 ZJH 靠左
    // ---- 一句说明（会让路，不撑宽中栏）
    m_pMaskHint = new ElidedChip(m_pMaskBar);
    m_pMaskHint->setObjectName(QStringLiteral("tplMaskHint"));
    applyFontRole(m_pMaskHint, FontRole::Caption);            // 20261104 ZJH 辅助字号
    pV->addWidget(m_pMaskHint);
    // ---- Esc：不要正在画的多边形 / 粘贴落点 / 手柄（涂好的照旧）
    m_pMaskEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    m_pMaskEsc->setContext(Qt::WidgetWithChildrenShortcut);   // 20261104 ZJH 本页或子控件有焦点时才触发
    m_pMaskEsc->setObjectName(QStringLiteral("tplMaskEsc"));  // 20261104 ZJH 与取样那个 Esc 分开叫
    m_pMaskEsc->setEnabled(false);                            // 20261104 ZJH 涂抹时才开（取样的 Esc 只在取样时开，两个不会同时开）
    connect(m_pMaskEsc, &QShortcut::activated, this, [this] {
        if (!m_bPainting) return;   // 20261104 ZJH 没在涂：不理
        armMaskPaint();             // 20261104 ZJH 按画法重装
        syncMaskBar();              // 20261104 ZJH 说明跟上
    });
    m_pMaskBar->hide();                  // 20261104 ZJH 缺省藏
    pCenterLay->addWidget(m_pMaskBar);   // 20261104 ZJH 摆在工具条下面
}

// 20261104 ZJH P5-6 按此刻的画法装好图上交互（先收掉手柄、拖框、逐点画、粘贴落点）
void TemplatePage::armMaskPaint() {
    disarmMaskTransient();                    // 20261104 ZJH 先全收
    if (!m_bPainting) return;                 // 20261104 ZJH 没在涂：收完就完
    HalconView* pView = m_pStrip->view();     // 20261104 ZJH 本页的大图视图
    switch (m_eMaskMode) {
    case MaskMode::Brush:                     // 20261104 ZJH 画笔：按住拖一笔
        pView->beginRoiEdit(QStringLiteral("freehand"), {{QStringLiteral("brush"), static_cast<double>(m_nBrushPx)}});
        break;
    case MaskMode::Rect:                      // 20261104 ZJH 矩形 / 选区：拖框
    case MaskMode::Select:
        pView->beginRoiDraw(QStringLiteral("rect1"));
        break;
    case MaskMode::Ellipse:                   // 20261104 ZJH 椭圆：从中心往外拖
        pView->beginRoiDraw(QStringLiteral("ellipse"));
        break;
    case MaskMode::Polygon:                   // 20261104 ZJH 多边形：逐点单击
        pView->beginPolygonDraw();
        break;
    }
}

// 20261104 ZJH P5-6 收起手柄、拖框、逐点画、粘贴落点（不动草稿：停住时最近一笔已进草稿）；最近一笔、选区作废
void TemplatePage::disarmMaskTransient() {
    HalconView* pView = m_pStrip->view();          // 20261104 ZJH 本页的大图视图
    pView->setChainDraw(QString());                // 20261104 ZJH 先关「在手柄外按下接着画」（下面收手柄时别再接）
    if (pView->stamping()) pView->cancelStamp();   // 20261104 ZJH 粘贴落点
    if (pView->polygonDrawing()) pView->cancelPolygonDraw();   // 20261104 ZJH 逐点画
    if (pView->roiDrawing()) pView->cancelRoiDraw();           // 20261104 ZJH 拖框
    if (pView->roiEditing()) pView->endRoiEdit(false);         // 20261104 ZJH 手柄 / 画笔收起不交
    pView->setRoiLiveReport(false);                // 20261104 ZJH 停住即报关掉
    m_bLastShape = false;                          // 20261104 ZJH 最近一笔不能再调了
    m_bSelection = false;                          // 20261104 ZJH 选区没了
    m_selRoi.clear();
}

// 20261104 ZJH P5-6 涂抹条跟上：露不露、颜色哪颗能点（此刻颜色这一条涂不了就换一个能涂的）、画法、笔宽、复制 / 剪切 / 粘贴、一句说明
void TemplatePage::syncMaskBar() {
    if (!m_pMaskBar) return;                       // 20261104 ZJH 还没建
    m_pMaskBar->setVisible(m_bPainting);           // 20261104 ZJH 在涂才露
    if (!m_bPainting || !m_pCtl) return;           // 20261104 ZJH 没在涂：其余不用管
    const bool bMask = m_pCtl->maskCapable();      // 20261104 ZJH 这一条能涂不关注（有掩模键）
    const bool bClutter = m_pCtl->clutterCapable();   // 20261104 ZJH 这一条能涂不关注但计分（有负区域键）
    if (m_eMaskColor == MaskColor::DontCare && !bMask) m_eMaskColor = bClutter ? MaskColor::Score : MaskColor::Care;   // 20261104 ZJH 换一个能涂的
    if (m_eMaskColor == MaskColor::Score && !bClutter) m_eMaskColor = bMask ? MaskColor::DontCare : MaskColor::Care;
    m_pMaskColors->button(static_cast<int>(MaskColor::DontCare))->setEnabled(bMask);
    m_pMaskColors->button(static_cast<int>(MaskColor::Score))->setEnabled(bClutter);
    m_pMaskColors->button(static_cast<int>(m_eMaskColor))->setChecked(true);   // 20261104 ZJH 此刻的颜色按下（setChecked 不发 idClicked）
    m_pMaskModes->button(static_cast<int>(m_eMaskMode))->setChecked(true);     // 20261104 ZJH 此刻的画法按下
    {
        const QSignalBlocker block(m_pBrushSpin);  // 20261104 ZJH 程序化改不回发
        m_pBrushSpin->setValue(m_nBrushPx);
    }
    m_pBrushSpin->setEnabled(m_eMaskMode == MaskMode::Brush);   // 20261104 ZJH 只有画笔用得上
    m_pBtnCopy->setEnabled(m_bSelection);          // 20261104 ZJH 框了选区才能复制
    m_pBtnCut->setEnabled(m_bSelection);           // 20261104 ZJH 同上
    m_pBtnPaste->setEnabled(m_clip.bValid);        // 20261104 ZJH 复制过才能粘贴
    // 20261104 ZJH 一句说明：粘贴落点优先，其次按画法
    QString strHint;
    if (m_pStrip->view()->stamping()) {
        strHint = tr("粘贴：单击落点（块的左上角）；Esc 放弃");
    } else {
        switch (m_eMaskMode) {
        case MaskMode::Brush:   strHint = tr("画笔：按住拖就涂「%1」").arg(maskColorName(m_eMaskColor)); break;
        case MaskMode::Rect:    strHint = tr("矩形：按住拖出一个就涂「%1」；拖手柄再调，在它外面按下画下一个").arg(maskColorName(m_eMaskColor)); break;
        case MaskMode::Ellipse: strHint = tr("椭圆：从中心按住往外拖就涂「%1」；拖手柄再调，在它外面按下画下一个").arg(maskColorName(m_eMaskColor)); break;
        case MaskMode::Polygon: strHint = tr("多边形：逐点单击、双击闭合就涂「%1」；Ctrl+Z 撤一个顶点，Esc 放弃").arg(maskColorName(m_eMaskColor)); break;
        case MaskMode::Select:  strHint = m_bSelection ? tr("选区：点「复制」或「剪切」；在选区外按下另框一块") : tr("选区：拖出一块，再点「复制」或「剪切」"); break;
        }
    }
    m_pMaskHint->setChipText(strHint + tr(" · 右键拖动平移、滚轮缩放"));   // 20261104 ZJH 左键归涂抹，平移走右键
}

// 20261104 ZJH P5-6 眼前这张图的宽高（涂完裁到图内用）
bool TemplatePage::maskImageSize(int* pnW, int* pnH) const {
    if (!m_pCtl || !m_pCtl->image().IsInitialized()) return false;   // 20261104 ZJH 没图
    try {
        *pnW = static_cast<int>(m_pCtl->image().Width().L());    // 20261104 ZJH 图宽
        *pnH = static_cast<int>(m_pCtl->image().Height().L());   // 20261104 ZJH 图高
    } catch (HalconCpp::HException&) {                           // 20261104 ZJH 读不出图幅
        return false;
    }
    return *pnW > 0 && *pnH > 0;                                 // 20261104 ZJH 有效图幅
}

// 20261104 ZJH P5-6 此刻的两层：草稿的，否则线上的；没有的那层留空
MaskLayers TemplatePage::currentMaskLayers() const {
    MaskLayers layers;                     // 20261104 ZJH 交回的两层
    if (!m_pCtl) return layers;            // 20261104 ZJH 没有控制器：两层都空
    HalconCpp::HRegion hoMask;             // 20261104 ZJH 掩模层
    if (m_pCtl->currentMaskRegion(&hoMask)) layers.hoMask = hoMask;
    HalconCpp::HRegion hoClutter;          // 20261104 ZJH 负区域层
    if (m_pCtl->currentClutterRegion(&hoClutter)) layers.hoClutter = hoClutter;
    return layers;
}

// 20261104 ZJH P5-6 两层交控制器进草稿（一步撤销、调机马上重训），叠加当场重画
void TemplatePage::commitMaskLayers(const MaskLayers& layers, const QString& strStep, const QString& strMergeKey) {
    if (!m_pCtl) return;                                                        // 20261104 ZJH 没有控制器：不交
    m_pCtl->setMaskLayers(layers.hoMask, layers.hoClutter, strStep, strMergeKey);   // 20261104 ZJH 两层都没变它不记步
    refreshRegionOverlay();                                                     // 20261104 ZJH 叠加跟上（changed 不重画图）
}

// 20261104 ZJH P5-6 此刻画法对应的形状键
QString TemplatePage::maskModeShape() const {
    switch (m_eMaskMode) {
    case MaskMode::Brush:   return QStringLiteral("freehand");
    case MaskMode::Ellipse: return QStringLiteral("ellipse");
    case MaskMode::Polygon: return QStringLiteral("polygon");
    case MaskMode::Rect:
    case MaskMode::Select:  break;
    }
    return QStringLiteral("rect1");   // 20261104 ZJH 矩形 / 选区
}

// 20261104 ZJH P5-6 拖 / 点出一个形状：选区记下；其余按此刻的颜色涂上、进草稿，挂手柄可再调、在手柄外按下接着画下一个
void TemplatePage::onMaskShapeDrawn(const QVariantMap& roi) {
    if (!m_bPainting || !m_pCtl || !m_pCtl->current()) return;   // 20261104 ZJH 没在涂 / 没选中
    HalconView* pView = m_pStrip->view();                       // 20261104 ZJH 本页的大图视图
    if (m_eMaskMode == MaskMode::Select) {                       // 20261104 ZJH 选区：记下、挂手柄
        m_selRoi = roi;                                          // 20261104 ZJH 选区
        m_bSelection = true;
        pView->setRoiLiveReport(true);                           // 20261104 ZJH 拖手柄改选区：停住即报
        pView->beginRoiEdit(QStringLiteral("rect1"), roi);
        pView->setChainDraw(QStringLiteral("rect1"));            // 20261104 ZJH 在它外面按下另框一块
        // 20261104 ZJH 手柄挂不上（没有 HALCON 窗口、形状无效）：选区照样记着，图上回到拖框（不然左键什么都不做）
        if (!pView->roiEditing()) {
            pView->setChainDraw(QString());
            pView->beginRoiDraw(QStringLiteral("rect1"));
        }
        syncMaskBar();
        return;
    }
    const QString strShape = maskModeShape();                    // 20261104 ZJH rect1 / ellipse / polygon
    const MaskLayers before = currentMaskLayers();               // 20261104 ZJH 涂这一笔之前的两层（再调从它重涂）
    HalconCpp::HRegion hoShape;                                  // 20261104 ZJH 这一笔的区域
    MaskLayers after;                                            // 20261104 ZJH 涂完的两层
    QString strErr;                                              // 20261104 ZJH 涂不上的原因
    int nW = 0, nH = 0;                                          // 20261104 ZJH 图幅
    if (!maskImageSize(&nW, &nH) || !RegionEditSession::shapeToRegion(strShape, roi, &hoShape, &strErr)
        || !paintStroke(before, hoShape, m_eMaskColor, nW, nH, &after, &strErr)) {
        m_pHint->setText(tr("这一笔没涂上：%1").arg(strErr));    // 20261104 ZJH 提示行说原因
        armMaskPaint();                                          // 20261104 ZJH 接着等下一笔
        return;
    }
    ++m_nStrokeSeq;                                              // 20261104 ZJH 新的一笔
    m_bLastShape = true;                                         // 20261104 ZJH 手柄挂着可再调
    m_strLastShape = strShape;
    m_eLastColor = m_eMaskColor;                                 // 20261104 ZJH 再调按这一笔自己的颜色
    m_layersBeforeLast = before;
    m_lastRoi = roi;
    m_strLastEntry = m_pCtl->current()->key();                   // 20261104 ZJH 涂在哪一条上
    commitMaskLayers(after, maskStrokeStep(m_eMaskColor), QStringLiteral("tplmask/%1/%2").arg(m_strLastEntry).arg(m_nStrokeSeq));
    m_layersAfterLast = currentMaskLayers();                     // 20261104 ZJH 评审 2：涂完的两层（再调前核对）
    pView->setRoiLiveReport(true);                               // 20261104 ZJH 拖手柄：停住即报（再调）
    pView->beginRoiEdit(strShape, roi);                          // 20261104 ZJH 手柄挂在这一笔上
    pView->setChainDraw(strShape);                               // 20261104 ZJH 在它外面按下接着画下一个
    if (!pView->roiEditing()) armMaskPaint();                    // 20261104 ZJH 手柄挂不上（没有 HALCON 窗口、形状无效）：这一笔不能再调，直接等下一笔
    syncMaskBar();
}

// 20261104 ZJH P5-6 画笔一笔：按此刻的颜色涂上、进草稿，接着刷
void TemplatePage::onMaskBrushStroke(const QVariantMap& roi) {
    if (!m_bPainting || !m_pCtl || !m_pCtl->current()) return;   // 20261104 ZJH 没在涂 / 没选中
    HalconCpp::HRegion hoShape;                                  // 20261104 ZJH 这一笔的区域
    MaskLayers after;                                            // 20261104 ZJH 涂完的两层
    QString strErr;                                              // 20261104 ZJH 涂不上的原因
    int nW = 0, nH = 0;                                          // 20261104 ZJH 图幅
    if (maskImageSize(&nW, &nH) && RegionEditSession::shapeToRegion(QStringLiteral("freehand"), roi, &hoShape, &strErr)
        && paintStroke(currentMaskLayers(), hoShape, m_eMaskColor, nW, nH, &after, &strErr)) {
        ++m_nStrokeSeq;                                          // 20261104 ZJH 新的一笔（每一笔一步撤销）
        m_strLastEntry = m_pCtl->current()->key();
        commitMaskLayers(after, maskStrokeStep(m_eMaskColor), QStringLiteral("tplmask/%1/%2").arg(m_strLastEntry).arg(m_nStrokeSeq));
    } else {
        m_pHint->setText(tr("这一笔没涂上：%1").arg(strErr));    // 20261104 ZJH 提示行说原因
    }
    if (m_bPainting && m_eMaskMode == MaskMode::Brush) {         // 20261104 ZJH 还在画笔：接着刷下一笔
        m_pStrip->view()->beginRoiEdit(QStringLiteral("freehand"), {{QStringLiteral("brush"), static_cast<double>(m_nBrushPx)}});
    }
}

// 20261104 ZJH P5-6 最近一笔 / 选区的手柄停住了：选区只换选区；最近一笔按「这一笔之前的两层 + 新形状」重涂（同一步撤销）
void TemplatePage::adjustMaskLastShape(const QVariantMap& roi) {
    if (!m_bPainting || !m_pCtl) return;                         // 20261104 ZJH 没在涂
    if (m_eMaskMode == MaskMode::Select) {                       // 20261104 ZJH 选区的手柄
        if (m_bSelection) m_selRoi = roi;                        // 20261104 ZJH 选区跟上
        return;
    }
    if (!m_bLastShape || roi == m_lastRoi) return;               // 20261104 ZJH 没有可调的 / 手柄没动
    const TemplateEntry* pE = m_pCtl->current();                 // 20261104 ZJH 选中的条目
    if (!pE || pE->key() != m_strLastEntry) return;              // 20261104 ZJH 条目换了：不按旧的重涂
    // 20261104 ZJH 评审 2：两层在这一笔之后被别处改过（撤回、撤销、别的工具）——按旧的「笔前两层」重涂会盖掉那次改动：手柄作废
    if (!sameMaskLayers(currentMaskLayers(), m_layersAfterLast)) {
        armMaskPaint();
        syncMaskBar();
        return;
    }
    HalconCpp::HRegion hoShape;                                  // 20261104 ZJH 改过的这一笔
    MaskLayers after;                                            // 20261104 ZJH 重涂完的两层
    QString strErr;                                              // 20261104 ZJH 涂不上的原因
    int nW = 0, nH = 0;                                          // 20261104 ZJH 图幅
    if (!maskImageSize(&nW, &nH) || !RegionEditSession::shapeToRegion(m_strLastShape, roi, &hoShape, &strErr)
        || !paintStroke(m_layersBeforeLast, hoShape, m_eLastColor, nW, nH, &after, &strErr)) {
        m_pHint->setText(tr("这一笔没能改：%1").arg(strErr));    // 20261104 ZJH 提示行说原因（草稿里还是改之前那样）
        return;
    }
    m_lastRoi = roi;                                             // 20261104 ZJH 记下此刻的形状
    commitMaskLayers(after, maskStrokeStep(m_eLastColor), QStringLiteral("tplmask/%1/%2").arg(m_strLastEntry).arg(m_nStrokeSeq));   // 20261104 ZJH 同键：1 s 内并进那一步
    m_layersAfterLast = currentMaskLayers();                     // 20261104 ZJH 评审 2：再调完的两层
}

// 20261031 ZJH 视图交回一笔图形（20261104 ZJH P5-6：涂抹时 = 画笔一笔，或最近一笔 / 选区的手柄收起时的终值）
void TemplatePage::onRoiEdited(const QVariantMap& roi) {
    if (!m_bPainting) return;                                    // 20261011 ZJH 模型框走 roiLiveChanged / roiDrawn
    if (roi.contains(QStringLiteral("brush"))) {                 // 20261104 ZJH 画笔一笔
        onMaskBrushStroke(roi);
        return;
    }
    if (m_eMaskMode == MaskMode::Select) {                       // 20261104 ZJH 选区手柄收起（在它外面按下另框一块）：选区作废，等新框
        m_bSelection = false;
        m_selRoi.clear();
        syncMaskBar();
        return;
    }
    adjustMaskLastShape(roi);                                    // 20261104 ZJH 最近一笔按手柄最后的位置定
    m_bLastShape = false;                                        // 20261104 ZJH 手柄收了：不能再调
    syncMaskBar();
}

// 20261104 ZJH P5-6 粘贴落点：复制的那一块左上角放在这里，块里按块重涂（裁到图内）；完了回到此刻的画法
void TemplatePage::onMaskStampPlaced(double dRow, double dCol) {
    if (!m_bPainting) return;                                    // 20261104 ZJH 没在涂
    MaskLayers after;                                            // 20261104 ZJH 贴完的两层
    QString strErr;                                              // 20261104 ZJH 贴不上的原因
    int nW = 0, nH = 0;                                          // 20261104 ZJH 图幅
    if (m_pCtl && m_pCtl->current() && maskImageSize(&nW, &nH) && pasteMaskClip(currentMaskLayers(), m_clip, dRow, dCol, nW, nH, &after, &strErr)) {
        ++m_nStrokeSeq;                                          // 20261104 ZJH 新的一步
        m_strLastEntry = m_pCtl->current()->key();
        commitMaskLayers(after, tr("掩模粘贴一块"), QStringLiteral("tplmask/%1/%2").arg(m_strLastEntry).arg(m_nStrokeSeq));
    } else {
        m_pHint->setText(tr("没贴上：%1").arg(strErr));          // 20261104 ZJH 提示行说原因
    }
    armMaskPaint();                                              // 20261104 ZJH 回到此刻的画法
    syncMaskBar();
}

// ---- 20261104 ZJH P5-6 涂抹条按钮（用例口子与按钮走同一个函数）

bool TemplatePage::setMaskColorUi(MaskColor eColor) {
    QAbstractButton* p = m_pMaskColors ? m_pMaskColors->button(static_cast<int>(eColor)) : nullptr;   // 20261104 ZJH 那一颗
    if (!maskBarShown() || !p || !p->isEnabled()) return false;   // 20261104 ZJH 条没露 / 灰着
    p->click();                                                   // 20261104 ZJH 同用户点
    return m_eMaskColor == eColor;
}

bool TemplatePage::setMaskModeUi(MaskMode eMode) {
    QAbstractButton* p = m_pMaskModes ? m_pMaskModes->button(static_cast<int>(eMode)) : nullptr;   // 20261104 ZJH 那一颗
    if (!maskBarShown() || !p || !p->isEnabled()) return false;   // 20261104 ZJH 条没露 / 灰着
    p->click();                                                   // 20261104 ZJH 同用户点
    return m_eMaskMode == eMode;
}

bool TemplatePage::setBrushSizeUi(int nPx) {
    if (!maskBarShown() || !m_pBrushSpin->isEnabled()) return false;   // 20261104 ZJH 条没露 / 不是画笔
    m_pBrushSpin->setValue(nPx);                                       // 20261104 ZJH 同用户改
    return m_nBrushPx == nPx;                                          // 20261104 ZJH 超范围被钳住 = 假
}

// 20261104 ZJH P5-6「全部设为当前颜色」（VisionPro 的 Erase All）：整张图涂成当前颜色；手柄 / 半截多边形先收（这一下盖过它们）
bool TemplatePage::pressMaskFillAll() {
    if (!m_bPainting || !m_pCtl || !m_pCtl->current()) return false;   // 20261104 ZJH 没在涂 / 没选中
    int nW = 0, nH = 0;                                                  // 20261104 ZJH 图幅
    if (!maskImageSize(&nW, &nH)) return false;                          // 20261104 ZJH 没图
    armMaskPaint();                                                      // 20261104 ZJH 收手柄、按画法重装
    MaskLayers after;                                                    // 20261104 ZJH 涂完的两层
    QString strErr;                                                      // 20261104 ZJH 涂不上的原因
    if (!paintAll(currentMaskLayers(), m_eMaskColor, nW, nH, &after, &strErr)) {
        m_pHint->setText(tr("没涂上：%1").arg(strErr));                  // 20261104 ZJH 提示行说原因
        return false;
    }
    ++m_nStrokeSeq;                                                      // 20261104 ZJH 新的一步
    m_strLastEntry = m_pCtl->current()->key();
    commitMaskLayers(after, tr("掩模全部设为「%1」").arg(maskColorName(m_eMaskColor)), QStringLiteral("tplmask/%1/%2").arg(m_strLastEntry).arg(m_nStrokeSeq));
    syncMaskBar();
    return true;
}

// 20261104 ZJH P5-6「复制」：选区里的两层拷一份（按下这一刻以手柄为准——停住即报每 150 ms 才读一次）
bool TemplatePage::pressMaskCopy() {
    if (!m_bPainting || !m_bSelection) return false;   // 20261104 ZJH 没在涂 / 没框选区
    QVariantMap roi = m_selRoi;                        // 20261104 ZJH 选区
    QVariantMap roiNow;                                // 20261104 ZJH 手柄此刻的位置
    if (m_pStrip->view()->currentRoi(&roiNow) && roiNow.contains(QStringLiteral("r1"))) roi = roiNow;
    int nW = 0, nH = 0;                                // 20261104 ZJH 图幅
    MaskClip clip;                                     // 20261104 ZJH 拷出来的那一块
    QString strErr;                                    // 20261104 ZJH 拷不了的原因
    const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };
    if (!maskImageSize(&nW, &nH) || !copyMaskRect(currentMaskLayers(), v("r1"), v("c1"), v("r2"), v("c2"), nW, nH, &clip, &strErr)) {
        m_pHint->setText(tr("没复制上：%1").arg(strErr));   // 20261104 ZJH 提示行说原因
        return false;
    }
    m_selRoi = roi;                                    // 20261104 ZJH 选区以这一刻为准（剪切接着擦它）
    m_clip = clip;                                     // 20261104 ZJH 记下
    m_pHint->setText(tr("复制了 %1 × %2 的一块：点「粘贴」再单击落点").arg(qRound(clip.dWidth)).arg(qRound(clip.dHeight)));
    syncMaskBar();
    return true;
}

// 20261104 ZJH P5-6「剪切」：复制，再把选区擦成「关注」（一步撤销）
bool TemplatePage::pressMaskCut() {
    if (!m_pCtl || !m_pCtl->current()) return false;   // 20261104 ZJH 没选中
    if (!pressMaskCopy()) return false;                // 20261104 ZJH 复制不成就不擦
    HalconCpp::HRegion hoSel;                          // 20261104 ZJH 选区
    MaskLayers after;                                  // 20261104 ZJH 擦完的两层
    QString strErr;                                    // 20261104 ZJH 擦不了的原因
    int nW = 0, nH = 0;                                // 20261104 ZJH 图幅
    if (!maskImageSize(&nW, &nH) || !RegionEditSession::shapeToRegion(QStringLiteral("rect1"), m_selRoi, &hoSel, &strErr)
        || !paintStroke(currentMaskLayers(), hoSel, MaskColor::Care, nW, nH, &after, &strErr)) {
        m_pHint->setText(tr("复制了，但选区没擦掉：%1").arg(strErr));   // 20261104 ZJH 提示行说原因
        return false;
    }
    ++m_nStrokeSeq;                                    // 20261104 ZJH 新的一步
    m_strLastEntry = m_pCtl->current()->key();
    commitMaskLayers(after, tr("掩模剪切一块"), QStringLiteral("tplmask/%1/%2").arg(m_strLastEntry).arg(m_nStrokeSeq));
    return true;
}

// 20261104 ZJH P5-6「粘贴」：进落点（光标处预览一个同样大的框，单击放下）
bool TemplatePage::pressMaskPaste() {
    if (!m_bPainting || !m_clip.bValid) return false;   // 20261104 ZJH 没在涂 / 没复制过
    disarmMaskTransient();                              // 20261104 ZJH 手柄 / 拖框先收（左键归落点）
    m_pStrip->view()->beginStamp(m_clip.dHeight, m_clip.dWidth);   // 20261104 ZJH 进落点
    syncMaskBar();                                      // 20261104 ZJH 说明换成「单击落点」
    return true;
}

bool TemplatePage::maskBarShown() const { return m_pMaskBar && !m_pMaskBar->isHidden(); }   // 20261104 ZJH 显式藏没藏（不看父部件露没露）
QString TemplatePage::maskHint() const { return m_pMaskHint ? m_pMaskHint->chipText() : QString(); }   // 20261104 ZJH 涂抹条上那一句

// ---------------------------------------------------------------- 20261011 ZJH Q3-T6 现场改模板

void TemplatePage::setProductionMode(bool bOn, const QString& strStation) {
    if (!m_pCtl) return;   // 20261031 ZJH 没有控制器：什么都不做
    if (bOn) {   // 20261103 ZJH U4：现场改模板是自己那一套样子——就地 / 返回先撤掉
        setEmbedded(false);
        setBackButton(QString());
    }
    endRoiUi();            // 20261011 ZJH 图上编辑收起（换了清单 / 来源）
    endRegionSession();    // 20261031 ZJH 掩模 / 负区域会话也收掉（不提交）
    m_bProduction = bOn;   // 20261031 ZJH 记下进出精简态
    if (m_pCtl->cavity()) m_pCtl->cavity()->setSuspended(bOn);   // 20261111 ZJH S2 修（评审重要 6）：精简态下穴位会话不起任何试跑、也不写（穴位区同时藏起）
    m_strProdStation = bOn ? strStation : QString();  // 20261031 ZJH 精简态记下工位，退出时清空
    m_pCtl->setGateWorse(bOn);   // 20261026 ZJH P2-t3（裁定 P2t-5）：生产态现场改模板留着回测门（变差不生效）
    m_pCtl->setLiveRetrain(!bOn);  // 20261026 ZJH P2-t4：生产态不自动重训（留「用当前帧重训」）
    m_pCtl->setCurrentFrameOnly(bOn);              // 20261011 ZJH 图像固定当前帧（选中时拷一份，之后不随新帧变）
    m_pCtl->setStationFilter(m_strProdStation);    // 20261011 ZJH 清单只露这个工位（关掉 = 全部）
    if (bOn) {                     // 20261031 ZJH 进精简态时
        m_pCtl->setTool(TplTool::Box);   // 20261011 ZJH 工具只留模型框
        if (!m_pCtl->current() && !m_pCtl->entries().vecEntries.isEmpty()) m_pCtl->select(m_pCtl->entries().vecEntries.first().key());  // 20261031 ZJH 没选中就选清单第一条（清单已滤成这个工位）
    }
    // 20261011 ZJH 精简态藏起：掩模 / 原点（回调机页改）、增删模板
    // 20261105 ZJH 负区域那颗不在这里（P5-6 起并进掩模工具、一直藏着：原来退出精简态会把它露回来）
    for (QWidget* w : {static_cast<QWidget*>(m_pBtnMask), static_cast<QWidget*>(m_pBtnOrigin),
                       static_cast<QWidget*>(m_pBtnErase), static_cast<QWidget*>(m_pBtnAdd), static_cast<QWidget*>(m_pBtnRemove)}) {
        w->setVisible(!bOn);  // 20261031 ZJH 进精简态藏起，退出时露回来
    }
    m_pProdTitle->setChipText(bOn ? tr("现场改模板 · %1").arg(strStation) : QString());  // 20261031 ZJH 页顶标题写上工位名，退出时清空
    m_pProdTitle->setVisible(bOn);  // 20261031 ZJH 标题只在精简态露
    m_pBtnCollapse->setVisible(bOn);  // 20261031 ZJH 「收起」只在精简态露
    // 20261031 ZJH 训练按钮的悬停说明按两态换（精简态说明下一件起用；20261102 ZJH 第 1 刀 P1d：调机态那句改成变差也照用）
    m_pBtnTrain->setToolTip(bOn ? tr("用当前帧重训：自动拿最近的生产图回测，通过才生效（下一件起用）；不过线上照旧并说原因")
                                : tr("用当前这张图训练：自动拿最近的生产图回测、留一个版本；比之前差也照样换上并标红（训练图上都找不到才不换），后悔用「撤回」或 Ctrl+Z"));
    m_strListSig.clear();   // 20261011 ZJH 清单重建（过滤变了）
    m_strRoiKey.clear();    // 20261031 ZJH 手柄按新清单的选中重挂
    applyTool();            // 20261031 ZJH 按当前工具重进图上编辑
    showImage();            // 20261031 ZJH 图与叠加按新的选中重画
    syncCenter();           // 20261031 ZJH 按钮与状态行跟上
    scheduleRefresh();      // 20261031 ZJH 清单与右栏推到下一轮重建
}

// ---------------------------------------------------------------- 20261103 ZJH U4 工作台上就地做

void TemplatePage::setEmbedded(bool bOn) {
    if (m_bEmbedded == bOn) {   // 20261103 ZJH 没变：只把页顶那一行对齐
        syncEmbedRow();
        return;
    }
    m_bEmbedded = bOn;          // 20261103 ZJH 记下
    if (!bOn) setSideHandedOut(false);   // 20261104 ZJH P3b：不就地了——右栏若还在整页右栏，收回来（整页 / 现场改模板要自己的右栏）
    applyDrawCardChrome();      // 20261104 ZJH P3b：「画模板」卡的标题与描边跟着（就地露、整页照旧）
    m_pLeft->setVisible(!bOn);  // 20261103 ZJH 左栏清单：就地做时藏（工具流程就在左边，选哪个工具就做哪个的模板）
    if (bOn) {   // 20261103 ZJH 增删模板挪到页顶「工具面板」前面（左栏藏了它们得有地方）
        const int nAt = m_pEmbedRowLay->indexOf(m_pBtnWorkspace);   // 20261103 ZJH 插在它前面
        m_pEmbedRowLay->insertWidget(nAt, m_pBtnRemove);
        m_pEmbedRowLay->insertWidget(nAt, m_pBtnAdd);
    } else {     // 20261103 ZJH 挪回左栏那一行
        m_pTplRowLay->addWidget(m_pBtnAdd);
        m_pTplRowLay->addWidget(m_pBtnRemove);
    }
    m_pBtnWorkspace->setVisible(bOn);              // 20261103 ZJH 「工具面板」只在就地做时露
    if (m_pCtl) m_pCtl->setPreferSetupImage(bOn);  // 20261103 ZJH 就地做先看工位的调机图（同卡尺那些工具看的那一张）
    m_strEmbedSig.clear();                         // 20261103 ZJH 页顶下拉重灌
    syncEmbedRow();
}

void TemplatePage::setBackButton(const QString& strText) {
    m_pBtnBack->setText(strText);              // 20261103 ZJH 字由宿主给（「返回向导」「返回工作台」）
    m_pBtnBack->setVisible(!strText.isEmpty());   // 20261103 ZJH 空 = 不露
    syncEmbedRow();                            // 20261103 ZJH 那一行露不露跟上
}

bool TemplatePage::listShown() const { return m_pLeft && !m_pLeft->isHidden(); }   // 20261103 ZJH 用例读：显式藏没藏

void TemplatePage::syncEmbedRow() {
    if (!m_pEmbedRow) return;   // 20261103 ZJH 构造期还没建好
    const bool bBack = !m_pBtnBack->text().isEmpty();       // 20261103 ZJH 宿主给了返回
    m_pEmbedRow->setVisible(m_bEmbedded || bBack);          // 20261103 ZJH 就地做或有返回才露这一行
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261103 ZJH 选中的条目
    m_pEmbedTitle->setChipText(pE ? tr("模板 · %1").arg(pE->strNode) : tr("模板"));   // 20261103 ZJH 做的是哪个工具的模板
    QStringList lstKeys, lstLabels;   // 20261103 ZJH 这个工具的几份模板
    if (pE && m_pCtl) {
        for (const TemplateEntry& e : m_pCtl->entries().vecEntries) {   // 20261103 ZJH 同工位同节点的都算
            if (e.strStation != pE->strStation || e.strNode != pE->strNode) continue;
            lstKeys << e.key();
            // 20261111 ZJH S3：停用的那份在名字后面标「（停用）」（同左栏清单）
            lstLabels << ((e.strTemplate.isEmpty() ? e.strLabel : e.strTemplate) + ((e.nTemplate >= 0 && !e.bTemplateOn) ? tr("（停用）") : QString()));
        }
    }
    const bool bMulti = m_bEmbedded && lstKeys.size() >= 2;   // 20261103 ZJH 两份以上才要选
    const QString strSig = lstKeys.join(QLatin1Char('|')) + QLatin1Char('#') + lstLabels.join(QLatin1Char('|'));   // 20261103 ZJH 名单签名
    if (strSig != m_strEmbedSig) {   // 20261103 ZJH 名单变了才重灌（正点着的下拉不被清掉）
        m_strEmbedSig = strSig;
        const QSignalBlocker blk(m_pEntryCombo);   // 20261103 ZJH 程序化灌不回发
        m_pEntryCombo->clear();
        for (int i = 0; i < lstKeys.size(); ++i) m_pEntryCombo->addItem(lstLabels.at(i), lstKeys.at(i));
    }
    if (pE) {   // 20261103 ZJH 下拉指着选中的那一份
        const QSignalBlocker blk(m_pEntryCombo);
        m_pEntryCombo->setCurrentIndex(static_cast<int>(lstKeys.indexOf(pE->key())));
    }
    m_pEntryCombo->setVisible(bMulti);
}

// 20261031 ZJH 用例读：这颗工具按钮有没有被显式藏起
bool TemplatePage::toolButtonShown(TplTool eTool) const {
    const QAbstractButton* p = m_pToolGroup->button(static_cast<int>(eTool));   // 20261011 ZJH 这颗工具按钮
    return p && !p->isHidden();                                                  // 20261011 ZJH 显式藏没藏（不看父部件露没露）
}

// ============================================================================
// 20261021 ZJH Q16b-P3 取样（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §3、取舍 B-b）：
// 匹配的模型框在本页拖草稿框、点训练才出候选 → 回测 → 写入；取样接在「拖框」这一步——单击 = 手拖了一个草稿框，训练仍由用户点。
// Ctrl 单击同单击（本页一次只框一个模型；要第二个匹配工具回编辑器加）
// ============================================================================

bool TemplatePage::touchable() const {
    // 20261102 ZJH 有控制器、不忙、有图、页面露着
    if (!m_pCtl || m_pCtl->busy() || !m_pCtl->image().IsInitialized() || !isVisible()) return false;
    const TemplateEntry* pE = m_pCtl->current();   // 20261021 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || m_pCtl->tool() != TplTool::Box) return false;   // 20261021 ZJH 模板类条目、工具是模型框
    // 20261102 ZJH 三个匹配；框是 rect1 的 modelRoi（20261109 ZJH R1：模型框规格改成 rect2 后照样可取样——取样给的是轴向框（老四键 = 转角 0），按 rect2 挂手柄再转）
    if (!vision::touch::touchTraits(vision::touch::touchToolOf(pE->strToolType)).bModelBox) return false;
    const QString strShape = roiShapeOf();   // 20261109 ZJH R1：模型框的编辑形状
    // 20261031 ZJH 键是「modelRoi」且框形状是 rect1 才可取样（20261109 ZJH R1：rect1 / rect2 都可）
    return m_pCtl->currentKeys().strRoiKey == QStringLiteral("modelRoi") && (strShape == QStringLiteral("rect1") || strShape == QStringLiteral("rect2"));
}

// 20261031 ZJH 开取样：先核能不能取，收掉图上编辑，再让视图进取样态
void TemplatePage::startTouch() {
    if (m_bTouch) return;   // 20261021 ZJH 已经开着
    if (!touchable()) {     // 20261021 ZJH 按钮本来灰着（兜底：用例 / 状态刚变）
        syncCenter();       // 20261031 ZJH 按钮状态摆回去
        m_pHint->setText(tr("这一条现在不能取样：选一条匹配模板、工具选「模型框」，有图且不在训练"));  // 20261031 ZJH 提示里说清为什么不能取样
        return;             // 20261031 ZJH 不开
    }
    endRegionSession();                      // 20261031 ZJH 掩模 / 负区域会话收掉（不提交）
    endRoiUi();   // 20261021 ZJH 收起模型框手柄 / 拖框：视图的取样与 ROI 编辑互斥
    if (!m_pStrip->view()->beginTouch()) {   // 20261021 ZJH 视图还被别的图上编辑占着（兜底）
        applyTool();   // 20261021 ZJH Q16b 评审 A-9：上面已收了手柄，开不成要挂回去
        m_pHint->setText(tr("图上正在编辑：先完成或取消再取样"));  // 20261031 ZJH 提示里说原因
        return;        // 20261031 ZJH 没开成
    }
    m_bTouch = true;   // 20261031 ZJH 记下取样已开
    m_strTouchKey = m_pCtl->current()->key();          // 20261021 ZJH 记下条目：换了就收
    m_touchLast = vision::touch::TouchProposal();       // 20261021 ZJH 新的一次
    m_pTouchEsc->setEnabled(true);                      // 20261021 ZJH Esc 退出
    // 20261031 ZJH 提示怎么用：停住看建议、单击当模型框
    m_pHint->setText(tr("把鼠标停在件上看模型框建议（浅蓝；红 = 不理想），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点「取样」退出"));
    syncCenter();   // 20261021 ZJH 按钮按下
}

// 20261031 ZJH 页面藏起时：离页收掉取样，再交基类
void TemplatePage::hideEvent(QHideEvent* pEvent) {
    endTouch();                   // 20261021 ZJH Q16b 评审 A-9 / B-6：离页收取样（回来是普通的模型框工具）
    QWidget::hideEvent(pEvent);   // 20261021 ZJH 照常
}

// 20261031 ZJH 退取样：清状态、视图退取样态、按钮弹起
void TemplatePage::endTouch() {
    if (!m_bTouch) {   // 20261021 ZJH 没开着：只把按钮摆正
        if (m_pBtnTouch) {  // 20261031 ZJH 按钮已经建好才摆
            const QSignalBlocker block(m_pBtnTouch);  // 20261031 ZJH 屏蔽信号：程序化弹起不当成用户点
            m_pBtnTouch->setChecked(false);           // 20261031 ZJH 按钮弹起
        }
        return;         // 20261031 ZJH 本来就没开：摆好按钮就够了
    }
    m_bTouch = false;   // 20261021 ZJH 先清状态：下面的调用可能绕回本类
    m_strTouchKey.clear();  // 20261031 ZJH 条目键清掉
    m_touchLast = vision::touch::TouchProposal();      // 20261031 ZJH 上次悬停的建议作废
    if (m_pTouchEsc) m_pTouchEsc->setEnabled(false);   // 20261021 ZJH Esc 还给别处
    m_pStrip->view()->endTouch();                       // 20261021 ZJH 视图退取样：预览清掉、光标复原
    const QSignalBlocker block(m_pBtnTouch);            // 20261031 ZJH 屏蔽信号：程序化弹起不回发
    m_pBtnTouch->setChecked(false);                     // 20261031 ZJH 按钮弹起
}

// 20261031 ZJH 按光标位置在选中条目的图上算模型框建议，参数 = 线上建模键叠查找期键
vision::touch::TouchProposal TemplatePage::touchProposeAt(double dRow, double dCol) const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;  // 20261031 ZJH 选中的条目（没有控制器时为空）
    if (!pE) return vision::touch::TouchProposal();   // 20261021 ZJH 没选条目（调用方已核过，兜底）
    // 20261021 ZJH 工具当前参数：线上建模键（对比度……）叠查找期键
    QVariantMap mapCur = m_pCtl->onlineModel();
    const QVariantMap mapLive = m_pCtl->liveParams();  // 20261031 ZJH 查找期键的当前值
    for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) mapCur.insert(it.key(), it.value());  // 20261031 ZJH 逐个叠到建模键上（同名以查找期为准）
    // 20261021 ZJH 拾取半径与窗口半宽按缩放换成图像像素（与编辑器共用取样模块的同一份换算）
    const HalconView* pView = m_pStrip->view();
    // 20261031 ZJH 视图缩放除以设备像素比（不足 1 按 1）再交给取样模块换算选项
    const vision::touch::TouchOptions opt = vision::touch::touchOptionsAtZoom(mapCur, pView->currentZoom() / std::max(1.0, pView->devicePixelRatioF()));
    // 20261031 ZJH 交回取样模块在光标处给的建议（工具种类按条目的工具类型认）
    return vision::touch::touchPropose(m_pCtl->image(), vision::touch::touchToolOf(pE->strToolType), dRow, dCol, opt);
}

// 20261031 ZJH 视图停手时：算光标处的建议、画预览、提示里说结论
void TemplatePage::onTouchHover(double dRow, double dCol) {
    if (!m_bTouch) return;   // 20261021 ZJH 不是本页开的取样
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    // 20261021 ZJH 视图被别的会话收了取样、条目换了、忙了：跟着收
    if (!pView->touchActive() || !touchable() || m_pCtl->current()->key() != m_strTouchKey) {
        endTouch();                        // 20261031 ZJH 收掉取样
        applyTool();                       // 20261031 ZJH 手柄按当前工具挂回去
        return;           // 20261031 ZJH 这次悬停不再算
    }
    m_dTouchRow = dRow;   // 20261021 ZJH 单击落在这里就用这次的建议
    m_dTouchCol = dCol;   // 20261031 ZJH 悬停处的列，单击时据此判是不是落在同一处
    vision::touch::TouchProposal p = touchProposeAt(dRow, dCol);  // 20261031 ZJH 按光标处算建议
    if (!p.bOk) {   // 20261021 ZJH 光标下没有完整的件 / 太小……：预览清掉、说原因
        m_touchLast = vision::touch::TouchProposal();             // 20261031 ZJH 记下的建议作废（单击不能用它）
        pView->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 预览清掉
        m_pHint->setText(p.strWhy);  // 20261031 ZJH 提示里说为什么不行
        return;                      // 20261031 ZJH 这次不记
    }
    // 20261021 ZJH 不理想（边太少 / 纹理太弱）画红、照样能用（MERLIC 用颜色表示适用度）
    pView->setTouchPreview(p.vecPreview, p.bPoor ? HalconView::TouchShade::Conflict : HalconView::TouchShade::Hover);
    // 20261031 ZJH 提示里写建议的概况，不理想时说明照样能用
    m_pHint->setText(p.bPoor ? tr("%1——照样能当模型框（单击）").arg(p.strSummary) : tr("%1——单击当模型框，再点「训练」").arg(p.strSummary));
    m_touchLast = std::move(p);   // 20261021 ZJH 记下：单击就用它
}

// 20261031 ZJH 视图单击时：建议进草稿当模型框、退取样、挂手柄
void TemplatePage::onTouchClicked(double dRow, double dCol, bool bCtrl) {
    if (!m_bTouch) return;   // 20261021 ZJH 不是本页开的取样
    if (!m_pStrip->view()->touchActive() || !touchable() || m_pCtl->current()->key() != m_strTouchKey) {   // 20261021 ZJH 同悬停：先对齐
        endTouch();          // 20261031 ZJH 收掉取样
        applyTool();         // 20261031 ZJH 手柄按当前工具挂回去
        return;              // 20261031 ZJH 这次单击不写
    }
    // 20261021 ZJH 单击落在最近一次悬停处：用那次的建议（预览里看到的就是写进去的）；否则当场算
    vision::touch::TouchProposal p = m_touchLast;
    if (!p.bOk || std::hypot(dRow - m_dTouchRow, dCol - m_dTouchCol) > 1.0) p = touchProposeAt(dRow, dCol);  // 20261031 ZJH 没有可用建议或离悬停处超过 1 像素：当场重算
    if (!p.bOk) {   // 20261021 ZJH 这里没有能用的框：不写，说原因（取样留着）
        m_pStrip->view()->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 预览清掉
        m_pHint->setText(p.strWhy);                 // 20261031 ZJH 提示里说原因
        m_pStrip->setFocus(Qt::OtherFocusReason);   // 20261021 ZJH Q16b 评审 B-11：单击可能把焦点交给了原生 HALCON 子窗口，拉回来 Esc 才管用
        return;                  // 20261031 ZJH 不写，取样留着
    }
    const QString strSummary = p.strSummary;   // 20261021 ZJH 收尾会清建议：一句话先拷出来
    m_pCtl->onRoiDrawn(p.roi);   // 20261021 ZJH 与手拖一个框同一条路：进草稿「已改未训练」
    endTouch();                  // 20261021 ZJH 退取样
    m_strRoiKey.clear();         // 20261031 ZJH 手柄按新的草稿框重挂
    applyTool();                 // 20261021 ZJH 新框带手柄挂出来（可再微调）
    // 20261031 ZJH 提示已框好，按有没有按 Ctrl 换说法
    m_pHint->setText(bCtrl ? tr("已框模型：%1——点「训练」生效（本页一次框一个模型，Ctrl 单击同单击）").arg(strSummary)
                           : tr("已框模型：%1——点「训练」生效").arg(strSummary));
}

// ---------------------------------------------------------------- 20261111 ZJH S3 「更多」区、金字塔层、标准形状、自动建议

// 20261111 ZJH S3：「更多」区按选中条目露 / 藏并喂内容。只模板类条目露；生产精简态（现场改模板只留模型框）不露。
// 层次的主人（条目键 | 模型主干名 | 层数）变了（换了条目、重训过）就复位到「全部」：旧的层号对不上新的模型
void TemplatePage::syncExtras() {
    if (!m_pCtl || !m_pExtrasPanel) return;   // 20261111 ZJH 没有控制器 / 还没建好 / 宿主先销毁了（QPointer 已空）
    TemplateExtras* pExtras = m_pCtl->extras();   // 20261111 ZJH 「更多」会话
    const TemplateEntry* pEntry = m_pCtl->current();   // 20261111 ZJH 选中的条目
    const bool bShow = pExtras && pEntry && pEntry->eKind == TrainKind::Template && !m_bProduction;   // 20261111 ZJH 露不露
    m_pExtrasPanel->setVisible(bShow);   // 20261111 ZJH 露 / 藏整个「更多」区
    if (!bShow) {   // 20261111 ZJH 藏着：层复位、画面回平常、参考图放掉
        m_strLevelOwner.clear();   // 20261111 ZJH 忘掉层次的主人
        leaveLevelView();   // 20261111 ZJH 看层中则回平常的画面
        if (pExtras) pExtras->releaseLevelBase();   // 20261111 ZJH 放掉垫底的参考图
        return;   // 20261111 ZJH 藏着：后面不用喂内容
    }
    const bool bOpen = m_pExtrasPanel->expanded();   // 20261111 ZJH 「更多」区展开着没有（收着的不读层次：评审 S3）
    if (!bOpen) {   // 20261111 ZJH 收起：退出看层并放掉垫底的参考图（评审 S1：收起后退不出看层、20 MP 图常驻）
        leaveLevelView();   // 20261111 ZJH 看层中则回平常的画面
        pExtras->releaseLevelBase();   // 20261111 ZJH 放掉垫底的参考图
    }
    ExtrasView viewExtras;   // 20261111 ZJH 喂给部件的内容
    QString strWhy;          // 20261111 ZJH 各按钮不能用的原因
    viewExtras.bExportOk = pExtras->exportCapable(&strWhy);   // 20261111 ZJH 能不能存模板包
    viewExtras.strExportWhy = viewExtras.bExportOk ? QString() : strWhy;   // 20261111 ZJH 灰着才带原因
    strWhy.clear();   // 20261111 ZJH 原因串复用，先清
    viewExtras.bImportOk = pExtras->importCapable(&strWhy);   // 20261111 ZJH 能不能装模板包
    viewExtras.strImportWhy = viewExtras.bImportOk ? QString() : strWhy;   // 20261111 ZJH 灰着才带原因
    strWhy.clear();   // 20261111 ZJH 原因串复用，先清
    viewExtras.bShapeOk = pExtras->shapeCapable(&strWhy);   // 20261111 ZJH 能不能做标准形状
    viewExtras.strShapeWhy = viewExtras.bShapeOk ? QString() : strWhy;   // 20261111 ZJH 灰着才带原因
    viewExtras.bBusy = m_pCtl->busy();   // 20261111 ZJH 训练 / 回测在途：写类按钮灰
    QString strLevelWhy;   // 20261111 ZJH 没有层次可看的原因
    viewExtras.nLevels = bOpen ? pExtras->levelCount(&strLevelWhy) : 0;   // 20261111 ZJH 展开着才读模型文件取层数
    viewExtras.strLevelWhy = bOpen ? strLevelWhy : tr("展开后读取");
    for (int n = 1; n <= viewExtras.nLevels; ++n) viewExtras.vecLevelPts.push_back(pExtras->levelPointCount(n));   // 20261111 ZJH 各层点数（滑块说明用）
    // 20261111 ZJH 层次的主人：条目键 | 模型主干名 | 层数；换了条目 / 重训过就复位（旧的层号对不上新的模型）
    const QString strOwner = pEntry->key() + QLatin1Char('|') + m_pCtl->modelStem() + QLatin1Char('|') + QString::number(viewExtras.nLevels);
    if (strOwner != m_strLevelOwner) {
        m_strLevelOwner = strOwner;   // 20261111 ZJH 记下新的主人
        m_pExtrasPanel->resetLevel();   // 20261111 ZJH 滑块拉回 0
        leaveLevelView();   // 20261111 ZJH 看层中则回平常的画面
    }
    m_pExtrasPanel->setView(viewExtras);   // 20261111 ZJH 喂内容（滑块上限、说明、按钮亮灭）
    if (m_nLevelView != 0 && m_pExtrasPanel->level() != m_nLevelView) leaveLevelView();   // 20261111 ZJH 层被夹回 0（层数变少了）：画面也回平常
}

// 20261112 ZJH 产线启用勾的悬停说明（建勾时与同步时共用这一处文字）
QString TemplatePage::tplOnTip() { return tr("勾上 = 产线训它、查它；去掉 = 停用（清单里照旧列着，随时能再启用）"); }

// 20261111 ZJH S3 修：多模板那一份的名字 / 启用行：只多模板的某一份露；内容变了才 setText / setChecked（用户敲了还没提交的字不冲掉）；在途 / 精简态只读
void TemplatePage::syncTemplateRow() {
    if (!m_pCtl || !m_pTplRow || !m_pTplName || !m_pTplOn) return;   // 20261111 ZJH 没有控制器 / 控件已没了
    const TemplateEntry* pEntry = m_pCtl->current();   // 20261111 ZJH 选中的条目
    const bool bShow = pEntry && pEntry->eKind == TrainKind::Template && pEntry->nTemplate >= 0;   // 20261111 ZJH 露不露
    const bool bSyncWas = m_bTplRowSyncing;   // 20261112 ZJH S3e：藏 / 露这一行时有焦点的名字框会失焦发 editingFinished——那是程序化重排，不是用户点了别处，期间不提交
    m_bTplRowSyncing = true;
    m_pTplRow->setVisible(bShow);   // 20261111 ZJH 露 / 藏这一行
    m_bTplRowSyncing = bSyncWas;
    if (!bShow) {   // 20261111 ZJH 藏着：忘掉对着哪条、丢掉没提交的字
        m_strTplRowKey.clear();   // 20261111 ZJH 忘掉对着哪一条
        m_bTplNameDirty = false;   // 20261111 ZJH 丢掉没提交的字
        if (m_pTplWarn) m_pTplWarn->hide();   // 20261112 ZJH P1b I4：红字提示也跟着藏
        return;   // 20261111 ZJH 不是多模板的某一份：没有这一行要同步
    }
    const bool bSameEntry = pEntry->key() == m_strTplRowKey;   // 20261111 ZJH 还是原来那一条
    m_bTplRowSyncing = true;   // 20261111 ZJH 程序化改期间不回发
    if (!bSameEntry || !m_bTplNameDirty) m_pTplName->setText(pEntry->strTemplate);   // 20261111 ZJH 换了条目 / 用户没在敲：刷成真名字；敲了一半的不动
    m_pTplOn->setChecked(pEntry->bTemplateOn);   // 20261111 ZJH 启用勾跟线上状态
    const bool bEdit = !m_pCtl->busy() && !m_bProduction;   // 20261111 ZJH 在途 / 精简态只读
    m_pTplName->setEnabled(bEdit);   // 20261111 ZJH 名字框能不能改
    // 20261112 ZJH 现象 C：没训练过的一份（没有参考图）不能「产线启用」——启用它产线整个节点装参数就失败。勾灰掉并带悬停说明；
    // 已经是启用着的（老方案里留下的）仍可点：让人至少能把它停用
    const bool bUntrainedOff = !pEntry->bTemplateOn && !m_pCtl->entryTrained(*pEntry);   // 20261112 ZJH 停用着、也没训练过：不能启用
    m_pTplOn->setEnabled(bEdit && !bUntrainedOff);   // 20261112 ZJH 启用勾能不能改（在途 / 精简态只读；没训练过且停用着的不能点）
    // 20261112 ZJH 悬停说明：不能启用时说为什么；其余照原来的启用 / 停用说明
    m_pTplOn->setToolTip(bUntrainedOff ? untrainedEnableWhy() : tplOnTip());
    // 20261112 ZJH P1b I4：已经启用着、却没训练的一份（老方案 / 导入 / 手改清单里留下的）：右栏红字说清后果与办法；勾仍可点，取消启用就行
    const bool bOnUntrained = pEntry->bTemplateOn && !m_pCtl->entryTrained(*pEntry);
    if (m_pTplWarn) m_pTplWarn->setVisible(bOnUntrained);
    m_bTplRowSyncing = false;   // 20261111 ZJH 程序化改结束，回发恢复
    if (!bSameEntry) m_bTplNameDirty = false;   // 20261111 ZJH 换了条目：旧条目没提交的字作废
    m_strTplRowKey = pEntry->key();   // 20261111 ZJH 记下现在对着哪一条
}

// 20261111 ZJH S3：金字塔层滑块拖了。0 = 全部（回平常的画面）；n = 只看第 n 层轮廓（手柄收起、画模板卡灰着：只读查看，不写参数）
void TemplatePage::onLevelChanged(int nLevel) {
    if (nLevel == m_nLevelView) return;   // 20261111 ZJH 没变
    m_nLevelView = nLevel;   // 20261111 ZJH 记下看哪一层
    // 20261112 ZJH 走查修复二项 4c：拉回「全部」后「正在看金字塔层次」这句不再成立——提示行此刻还是它就清掉（别人后来写的提示不动）
    if (nLevel == 0 && m_pHint->text() == tr("正在看金字塔层次（只读）：拉回「全部」继续画模板")) m_pHint->clear();
    endTouch();   // 20261111 ZJH 取样与看层互斥
    if (nLevel > 0) {   // 20261111 ZJH 进看层：手柄与涂抹收起
        endRoiUi();   // 20261111 ZJH 模型框手柄收起
        endRegionSession();   // 20261111 ZJH 涂抹会话收起
        m_pHint->setText(tr("正在看金字塔层次（只读）：拉回「全部」继续画模板"));
    }
    m_strRoiKey.clear();   // 20261111 ZJH 手柄按新状态重挂（看层时 applyTool 会全收）
    applyTool();   // 20261111 ZJH 按新状态重挂图上编辑
    showImage();   // 20261111 ZJH 重画中栏图
}

// 20261111 ZJH S3：退出看层——层号已回 0（滑块被复位 / 夹回，不发信号）：手柄重挂、画面回平常
void TemplatePage::leaveLevelView() {
    if (m_nLevelView == 0) return;   // 20261111 ZJH 本来就不在看层：什么都不做
    m_nLevelView = 0;   // 20261111 ZJH 层号回 0
    if (m_pHint->text() == tr("正在看金字塔层次（只读）：拉回「全部」继续画模板")) m_pHint->clear();   // 20261112 ZJH 走查修复二项 4c：退出看层，这句不再成立
    if (m_pExtrasPanel) m_pExtrasPanel->resetLevel();   // 20261111 ZJH 滑块也拉回 0（不发信号）
    if (m_pCtl && m_pCtl->extras()) m_pCtl->extras()->releaseLevelBase();   // 20261111 ZJH 评审 S3：离开看层放掉垫底的参考图
    m_strRoiKey.clear();   // 20261111 ZJH 手柄重挂
    applyTool();   // 20261111 ZJH 按平常状态重挂图上编辑
    showImage();   // 20261111 ZJH 画回平常的图
}

// 20261111 ZJH S3：画第 m_nLevelView 层——同窗口的模板浏览窗：垫线上模型的参考图、叠那一层的轮廓（只画这一层，不掺别的：这条滑块要回答的问题是「这一层还剩多少点」）
void TemplatePage::showLevelView() {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    TemplateExtras* pEx = m_pCtl ? m_pCtl->extras() : nullptr;   // 20261111 ZJH 「更多」会话
    if (!pE || !pEx) return;   // 20261111 ZJH 没选中 / 没会话：不画
    const HalconCpp::HImage hoBase = pEx->levelBaseImage();   // 20261111 ZJH 参考图
    if (!hoBase.IsInitialized()) {   // 20261111 ZJH 读不出参考图：这次看不了，回平常
        m_nLevelView = 0;   // 20261111 ZJH 读不出参考图：层号退回 0
        if (m_pExtrasPanel) m_pExtrasPanel->resetLevel();   // 20261111 ZJH 滑块也拉回 0
        m_pHint->setText(tr("看不了金字塔层次：这个模型的参考图读不出"));   // 20261111 ZJH 说原因
        showImage();   // 20261111 ZJH 回平常的画面
        return;   // 20261111 ZJH 这次看不了：不往下画
    }
    RecordView v;   // 20261111 ZJH 显示数据（照 showImage 的写法）
    v.strStation = pE->strStation;   // 20261111 ZJH 所属工位
    v.bHasFrame = true;   // 20261111 ZJH 有图可画
    auto pFrame = std::make_shared<abi::Frame>();   // 20261111 ZJH 垫底图的帧
    pFrame->hoImage = hoBase;   // 20261111 ZJH 帧里放线上模型的参考图
    v.pFrame = pFrame;   // 20261111 ZJH 显示数据带上这一帧
    auto pPack = std::make_shared<vision::DisplayPack>();   // 20261111 ZJH 只放这一层的轮廓
    pPack->overlays = pEx->levelContours(m_nLevelView);   // 20261111 ZJH 叠加 = 这一层的轮廓
    v.pDisplay = pPack;   // 20261111 ZJH 显示数据带上叠加
    HalconView* pView = m_pStrip->view();   // 20261111 ZJH 大图视图
    m_pStrip->showRecord(v, pE->strNode);   // 20261111 ZJH 预览条按这个节点画图与叠加
    m_pStrip->hideWave();                   // 20261111 ZJH 曲线 / 波形收起（看层时不画结果）
    m_pStrip->hideProfile();
    pView->clearEditRegion();               // 20261111 ZJH 掩模 / 负区域两层先清（回平常时 showImage 再画）
    pView->clearSecondEditRegion();
    pView->setPickMarker(false, 0.0, 0.0);  // 20261111 ZJH 定位点十字先收
    m_bRefContoursShown = false;
}

// 20261111 ZJH S3：点了「标准形状…」：取参数 → 合成、框进草稿、开训练。取参数的小对话框算一层对话框（用例经 setStandardShapeAsker 注入、不弹框）
void TemplatePage::onStandardShape() {
    if (!m_pCtl || !m_pCtl->extras()) return;   // 20261111 ZJH 没控制器 / 没会话：不做
    QString strWhy;   // 20261111 ZJH 不能做的原因
    if (!m_pCtl->extras()->shapeCapable(&strWhy)) {
        m_pHint->setText(strWhy);   // 20261111 ZJH 说原因
        m_pHint->setProperty("level", 2);   // 20261111 ZJH 警告色
        emit pageMessage(strWhy, 2);   // 20261111 ZJH 同步给宿主底栏
        return;   // 20261111 ZJH 不能做：到此为止
    }
    StandardShapeSpec spec;   // 20261111 ZJH 用户选的形状
    const bool bOk = m_fnAskShape ? m_fnAskShape(&spec) : askStandardShape(this, &spec);   // 20261111 ZJH 取参数
    if (!bOk) return;         // 20261111 ZJH 用户取消
    endTouch();               // 20261111 ZJH 图要换：先收取样、手柄与掩模会话
    endRoiUi();   // 20261111 ZJH 模型框手柄收起
    endRegionSession();   // 20261111 ZJH 涂抹会话收起
    leaveLevelView();   // 20261111 ZJH 看层中：先回平常
    m_pCtl->extras()->applyStandardShape(spec);   // 20261111 ZJH 合成 → 换图 → 框进草稿 → 开训练（没权限 / 合成失败时控制器说原因）
    m_strRoiKey.clear();      // 20261111 ZJH 手柄按新的草稿框重挂
    applyTool();   // 20261111 ZJH 手柄按新草稿框重挂
    showImage();   // 20261111 ZJH 重画中栏图
}

// 20261111 ZJH S3：点了「自动建议」：工具切到模型框、猜一个框放进草稿（猜不出只说原因、不动画面），手柄按新框重挂
void TemplatePage::onSuggestBox() {
    if (!m_pCtl || !m_pCtl->extras()) return;   // 20261111 ZJH 没控制器 / 没会话：不做
    leaveLevelView();   // 20261111 ZJH 看层中：先回平常的画面（建议的框要挂手柄）
    endTouch();               // 20261111 ZJH 取样与建议互斥
    endRegionSession();       // 20261111 ZJH 涂抹收掉（不提交）
    m_pCtl->endTestView();    // 20261111 ZJH 「测试」之后只画着结果：回到调框
    m_pCtl->setTool(TplTool::Box);   // 20261111 ZJH 工具切到模型框（建议的就是模型框）
    m_pCtl->extras()->suggestBox();  // 20261111 ZJH 猜、放进草稿、说一句
    m_strRoiKey.clear();      // 20261111 ZJH 手柄按新的草稿框重挂
    applyTool();   // 20261111 ZJH 手柄按新草稿框重挂
    showImage();   // 20261111 ZJH 重画中栏图
}

// ---------------------------------------------------------------- 20261104 ZJH P3b 右栏交给整页右栏、「画模板」卡

// 20261104 ZJH P3b：右栏交给宿主 / 收回。交出去：从滚动区取出（父清空）、滚动区藏起，宿主随后 addWidget 换父、show；
// 收回：放回滚动区（换父回来，宿主布局里那一项随换父自动摘掉）、滚动区露出。只动父子关系与露藏，内容一概不碰
void TemplatePage::setSideHandedOut(bool bOut) {
    if (bOut == m_bSideOut || !m_pSideHost) return;   // 20261104 ZJH 没变 / 容器已没了：不动（反复摆不抖）
    m_bSideOut = bOut;                                // 20261104 ZJH 记下此刻在哪
    QLayout* pHostL = m_pSideHost->layout();          // 20261104 ZJH 容器的竖排
    if (bOut) {                                       // 20261104 ZJH 交出去
        m_pSideScroll->takeWidget();                  // 20261104 ZJH 从滚动区取出（父清空；宿主马上换父进它的布局）
        m_pSideScroll->hide();                        // 20261104 ZJH 本页的滚动区藏起（中间一格只剩画模板卡、图像来源、图、效果条）
        // 20261104 ZJH 左右留边与整页右栏的参数面板一样（它左右 12；本页内容自己左右各 4，容器补上差）：两边的名字、编辑器一列对齐
        pHostL->setContentsMargins(uiTokens().nSpace3 - uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace3 - uiTokens().nSpace1, 0);
        applyDrawCardChrome();                        // 20261104 ZJH 合并 ui-align-steps：右栏交出去了才是「画模板」卡的样子（见 applyDrawCardChrome）
        return;                                       // 20261104 ZJH 交给宿主
    }
    pHostL->setContentsMargins(0, 0, 0, 0);           // 20261104 ZJH 在本页时贴边（同原来）
    m_pSideScroll->setWidget(m_pSideHost);            // 20261104 ZJH 放回滚动区（换父回来、露出）
    m_pSideScroll->show();                            // 20261104 ZJH 滚动区露出
    applyDrawCardChrome();                            // 20261104 ZJH 合并 ui-align-steps：右栏收回本页——工具条回一排按钮的旧样子
    syncSideWidth();                                  // 20261104 ZJH P5-6：收回本页按内容定最窄
}

// 20261104 ZJH P3b 用例：某个图上工具的按钮（编号 = TplTool 的值；没有 = 空）
QPushButton* TemplatePage::toolButton(TplTool eTool) const {
    return qobject_cast<QPushButton*>(m_pToolGroup->button(static_cast<int>(eTool)));   // 20261104 ZJH 按编号取
}

// 20261104 ZJH P3b：右栏此刻列着 / 管着的参数键——查找期、建模（右栏列的那些）、框 / 掩模 / 负区域 / 参考图 / 模型文件、原点、模板表；没选中 = 空
QStringList TemplatePage::sideKeys() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261104 ZJH 选中的条目
    if (!pE) return QStringList();                                    // 20261104 ZJH 没选中：一个都不管
    QStringList lst;                                                  // 20261104 ZJH 交回的键
    // 20261104 ZJH P3 评审第 10 条：与 rebuildSide 收同样的键——查找期、建模两节只在模板类条目列（训练集 / 交付包条目右栏不列它们：
    // 这里也收了的话整页右栏的参数面板跳过、模板页右栏又不列，两边都不显示）
    if (pE->eKind == TrainKind::Locator) lst << m_pCtl->liveParams().keys();   // 20261105 ZJH P6-2 几何定位：框与现场参数都在本页改
    if (pE->eKind == TrainKind::Template) {
        lst << m_pCtl->liveParams().keys();                           // 20261104 ZJH 查找期（「参数」一节）
        for (const TplParamRow& r : m_pCtl->modelRows()) lst << r.strKey;   // 20261104 ZJH 建模参数（含高级）
    }
    if (pE->eKind == TrainKind::Template) {                           // 20261104 ZJH 模板类：图上工具管的那几样
        const TrainKeys keys = m_pCtl->currentKeys();                 // 20261104 ZJH 选中条目的键集
        for (const QString& strKey : {keys.strRoiKey, keys.strMaskKey, keys.strClutterKey, keys.strRefKey, keys.strModelFileKey}) {
            if (!strKey.isEmpty()) lst << strKey;                     // 20261104 ZJH 有这个键才算
        }
        if (keys.bOrigin) lst << QStringLiteral("originRow") << QStringLiteral("originCol");   // 20261104 ZJH 原点（单份是节点级原点偏移）
        if (pE->strToolType == QLatin1String("ShapeMatch")) lst << keyTemplates();            // 20261104 ZJH 模板表（增删模板在页顶）
    }
    lst.removeDuplicates();   // 20261104 ZJH 去重
    return lst;               // 20261104 ZJH 交回
}

// 20261104 ZJH P3b：「画模板」卡的标题与描边——就地做时露（原型 shapePage 的卡），整页 / 现场改模板照旧（「工具」字样 + 一排按钮）
void TemplatePage::applyDrawCardChrome() {
    if (!m_pDrawCard || !m_pDrawHead || !m_pToolLabel) return;   // 20261104 ZJH 构造期还没建好
    // 20261104 ZJH 就地做、且右栏交给了宿主（检测工位中间 6 列 / 右栏 3 列）才是卡的样子。
    // 合并 ui-align-steps：对位就地开着模板时整页右栏整列让开（P5-5）、模板页带着自己的右栏——那里照旧一排按钮，卡的标题行省下来给大图
    //（用户 11-04「图像被压缩了」：卡多占的一行让大图掉到中间高度的四成以下）
    const bool bCard = m_bEmbedded && m_bSideOut;
    m_pDrawHead->setVisible(bCard);                               // 20261104 ZJH 卡标题行
    m_pToolLabel->setVisible(!bCard);                             // 20261104 ZJH 「工具」字样（卡有自己的标题）
    // 20261104 ZJH 卡里留边（左右 8、上下 4，同工作区卡片本体）；整页贴边，看上去同原来
    m_pDrawCard->layout()->setContentsMargins(bCard ? hvMargins(uiTokens().nSpace2, uiTokens().nSpace1) : QMargins());
    const ThemeTokens& t = Theme::instance().tokens();   // 20261104 ZJH 当前主题令牌
    // 20261104 ZJH 描边同工作区卡片本体（次要色细边、面板底、小圆角），说明那一句次要色；整页不描边
    m_pDrawCard->setStyleSheet(bCard ? QStringLiteral("QFrame#tplDrawCard{border:1px solid %1;border-radius:%2px;background:%3;}QLabel#tplDrawCardHint{color:%1;}")
                                           .arg(t.colorTextDim.name()).arg(t.nRadiusSm).arg(t.colorPanel.name())
                                     : QString());   // i18n: skip（样式表）
}

}   // namespace quartz::ui
