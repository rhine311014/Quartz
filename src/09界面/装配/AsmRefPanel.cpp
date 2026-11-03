// 20261102 ZJH 第 2 刀 P1 目标+对象位置的基准面板（见头文件）
#include "AsmRefPanel.h"
#include "AsmStepCore.h"   // assembly::asmRefOf / asmReferenceFromLastShot：读基准、取最近一拍的对象位姿
#include "AsmTrunk.h"      // assembly::positionStationName：位置工位名的拼法
#include "ElidedChip.h"    // 会让路的说明行（位置名长时不撑宽右栏）
#include "UiMetrics.h"     // 20261102 ZJH uiTokens：排间距取刻度令牌（P3-i）
#include "WheelGuard.h"    // 没焦点的数框不吃滚轮（检查器整页在滚动区里，翻页时指针扫过不能改基准）

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr int kIdleMs = 800;   // 20261102 ZJH 停手多久写进去（同向导第 1 步、机台页的 0.8 s）
const char* const kSpinNames[3] = {"refX", "refY", "refA"};   // 20261102 ZJH 三个数框的对象名（像素列、像素行、角度）

// 20261102 ZJH 两个位姿在数框精度（3 位小数）上一样——一样就不写（不进撤销栈、不记审计）
bool samePose(const align::Pose& a, const align::Pose& b) {
    constexpr double kEps = 5e-4;   // 20261102 ZJH 半个最末位
    return std::abs(a.dX - b.dX) < kEps && std::abs(a.dY - b.dY) < kEps && std::abs(a.dDeg - b.dDeg) < kEps;   // 20261102 ZJH 三个数都在半个最末位以内
}

// 20261102 ZJH 数框正在输入（有焦点、框里的字还不是值的写法）：刷新不能动它（同向导的 isEditing）
bool isTyping(const QDoubleSpinBox* pSpin) {
    return pSpin->hasFocus() && pSpin->cleanText() != pSpin->textFromValue(pSpin->value());   // 20261102 ZJH 有焦点且字与值不一致
}

}  // namespace

// 20261102 ZJH 构造：竖排一个位置一行；停手计时器到点把等着的那一行写进去
AsmRefPanel::AsmRefPanel(QWidget* pParent) : QWidget(pParent) {
    m_pLay = new QVBoxLayout(this);           // 20261102 ZJH 一个位置一行
    m_pLay->setContentsMargins(0, 0, 0, 0);   // 20261102 ZJH 不留边（宿主自己留）
    m_pIdle = new QTimer(this);               // 20261102 ZJH 停手 0.8 s 生效
    m_pIdle->setSingleShot(true);             // 20261102 ZJH 只跑一次
    m_pIdle->setInterval(kIdleMs);            // 20261102 ZJH 0.8 s
    // 20261102 ZJH 到点：把等着的那一行写进去（先摘下再写：写的时候可能又有新的改动排进来）
    connect(m_pIdle, &QTimer::timeout, this, [this] {
        const QString strPos = m_strPending;   // 20261102 ZJH 等着的位置
        m_strPending.clear();                  // 20261102 ZJH 摘下
        if (!strPos.isEmpty()) commitSpins(strPos);   // 20261102 ZJH 有就写
    });
}

// 20261102 ZJH 换钩子：立刻按新钩子刷一次
void AsmRefPanel::setHooks(const AsmRefPanelHooks& hooks) {
    m_hooks = hooks;   // 20261102 ZJH 换上
    refresh();         // 20261102 ZJH 字与能不能点跟上
}

// 20261102 ZJH 换装配工位 / 定义：目标+对象位置变了（或换了工位）才重摆
void AsmRefPanel::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    const bool bNewStation = strStation != m_strStation;   // 20261102 ZJH 换了工位
    m_strStation = strStation;   // 20261102 ZJH 记下工位
    m_def = def;                 // 20261102 ZJH 记下定义
    QStringList lst;             // 20261102 ZJH 这一次的目标+对象位置（名|位置工位）
    for (const assembly::AsmPosition& p : def.vecPositions) {   // 20261102 ZJH 逐个位置
        if (p.eRole == assembly::AsmRole::TargetRef) lst << p.strName + QLatin1Char('|') + positionStationOf(p);   // 20261102 ZJH 只收目标+对象
    }
    if (bNewStation || lst != m_lstRows) {   // 20261102 ZJH 换了工位或位置变了：重摆
        m_lstRows = lst;                     // 20261102 ZJH 记下这次摆的
        m_setDirty.clear();                  // 20261102 ZJH 改了没写的数作废（行都换了）
        m_strPending.clear();                // 20261102 ZJH 停手计时等着的也作废
        m_pIdle->stop();                     // 20261102 ZJH 停计时
        rebuildRows();                       // 20261102 ZJH 重摆
    }
    refresh();   // 20261102 ZJH 字与数框跟上
}

// 20261102 ZJH 宿主此刻不让设（空 = 能设）
void AsmRefPanel::setBlocked(const QString& strWhy) {
    if (strWhy == m_strBlocked) return;   // 20261102 ZJH 没变：不刷（轮询会反复调）
    m_strBlocked = strWhy;                // 20261102 ZJH 记下
    refresh();                            // 20261102 ZJH 按钮与数框亮灭跟上
}

// 20261102 ZJH 按 m_lstRows 重摆：旧行先藏、推到下一拍删（可能正在它自己的信号里）；新行三排：说明 / 两颗按钮 / 三个数框
void AsmRefPanel::rebuildRows() {
    for (QWidget* w : findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {   // 20261102 ZJH 旧行逐个摘掉
        m_pLay->removeWidget(w);     // 20261102 ZJH 先从布局里摘下
        w->setProperty("gone", true);   // 20261102 ZJH 等着删：刷字、用例口子、离开数框都跳过它
        w->setObjectName(QString());    // 20261102 ZJH 清掉对象名，免得按名字找到它
        w->hide();                      // 20261102 ZJH 先藏起（有焦点的数框这时发 editingFinished：m_setDirty 已清，不会写）
        w->deleteLater();               // 20261102 ZJH 推到下一拍删
    }
    for (const assembly::AsmPosition& p : m_def.vecPositions) {   // 20261102 ZJH 按位置逐个建一行
        if (p.eRole != assembly::AsmRole::TargetRef) continue;   // 20261102 ZJH 只给目标+对象位置建
        const QString strPos = p.strName;                         // 20261102 ZJH 这一行的位置
        auto* pRow = new QWidget(this);                           // 20261102 ZJH 这一行的容器
        pRow->setObjectName(QStringLiteral("ref_") + strPos);     // 20261102 ZJH 对象名带位置名，按位置找这一行
        pRow->setProperty("position", strPos);                    // 20261102 ZJH 记下位置名，刷字时用
        auto* pV = new QVBoxLayout(pRow);                         // 20261102 ZJH 三排竖着摆（右栏窄：按钮与数框一排放不下）
        pV->setContentsMargins(0, 0, 0, 0);                       // 20261102 ZJH 行内不留边
        pV->setSpacing(uiTokens().nSpace1);                       // 20261102 ZJH 排与排之间留一点（P3-i：取刻度令牌）
        auto* pText = new ElidedChip(pRow);                       // 20261102 ZJH 第一排：基准说明（会让路）
        pText->setObjectName(QStringLiteral("refText"));          // 20261102 ZJH 按名字找它刷字
        pV->addWidget(pText);                                     // 20261102 ZJH 摆上
        auto* pBtns = new QHBoxLayout();                          // 20261102 ZJH 第二排：两颗按钮
        pBtns->setContentsMargins(0, 0, 0, 0);                    // 20261102 ZJH 不留边
        auto* pLast = new QPushButton(tr("设为基准（当前这件）"), pRow);   // 20261102 ZJH 取最近一拍的对象位姿
        pLast->setObjectName(QStringLiteral("refLast"));          // 20261102 ZJH 用例按名字找它
        pLast->setProperty("tipNormal", tr("把这个位置最近一拍的对象位姿设为基准：先把件摆在要对准的位置、拍一次对象"));   // 20261102 ZJH 能点时的说明
        connect(pLast, &QPushButton::clicked, this, [this, strPos] { setReference(strPos, 0); });   // 20261102 ZJH 点了按当前这件设
        pBtns->addWidget(pLast);                                  // 20261102 ZJH 摆进按钮排
        auto* pCenter = new QPushButton(tr("用图像中心"), pRow);  // 20261102 ZJH 图像中心作基准
        pCenter->setObjectName(QStringLiteral("refCenter"));      // 20261102 ZJH 用例按名字找它
        pCenter->setProperty("tipNormal", tr("基准 = 这台相机最近一帧的图像中心、角度 0"));   // 20261102 ZJH 能点时的说明
        connect(pCenter, &QPushButton::clicked, this, [this, strPos] { setReference(strPos, 1); });   // 20261102 ZJH 点了按图像中心设
        pBtns->addWidget(pCenter);                                // 20261102 ZJH 摆进按钮排
        pBtns->addStretch(1);                                     // 20261102 ZJH 按钮靠左
        pV->addLayout(pBtns);                                     // 20261102 ZJH 第二排摆上
        auto* pSpins = new QHBoxLayout();                         // 20261102 ZJH 第三排：X / Y / θ 三个数框
        pSpins->setContentsMargins(0, 0, 0, 0);                   // 20261102 ZJH 不留边
        const QString arrLabel[3] = {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("θ")};   // i18n: skip（坐标轴记号）
        for (int k = 0; k < 3; ++k) {                             // 20261102 ZJH 三个数框依次建
            pSpins->addWidget(new QLabel(arrLabel[k], pRow));     // 20261102 ZJH 轴记号
            auto* pSpin = new QDoubleSpinBox(pRow);               // 20261102 ZJH 数框
            pSpin->setObjectName(QLatin1String(kSpinNames[k]));   // 20261102 ZJH 按名字找它取值
            pSpin->setDecimals(3);                                // 20261102 ZJH 三位小数
            pSpin->setRange(k < 2 ? -100000.0 : -360.0, k < 2 ? 100000.0 : 360.0);   // 20261102 ZJH 前两个是像素坐标，第三个是角度
            pSpin->setSuffix(k < 2 ? tr(" px") : tr(" °"));       // 20261102 ZJH 单位后缀
            pSpin->setToolTip(tr("改完离开数框（或停手 0.8 秒）就写成基准，不用再点按钮；撤销用顶栏撤销或 Ctrl+Z"));   // 20261102 ZJH 改了就生效
            pSpin->setProperty("tipNormal", pSpin->toolTip());    // 20261102 ZJH 能改时的说明
            pSpin->setFocusPolicy(Qt::StrongFocus);               // 20261102 ZJH 滚轮不给焦点（缺省 WheelFocus 时守卫拦不住）
            pSpin->installEventFilter(new WheelGuard(pSpin));     // 20261102 ZJH 没焦点的滚轮交给外层滚动区
            // 20261102 ZJH 用户改了数（箭头、滚轮、打字）：记下、开始停手计时；程序填数不算
            connect(pSpin, &QDoubleSpinBox::valueChanged, this, [this, strPos] {
                if (!m_bFilling) onSpinEdited(strPos);   // 20261102 ZJH 不是程序在填才算用户改动
            });
            // 20261102 ZJH 离开数框 / 回车：改过就当场写（不等停手计时）
            connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strPos, pRow] {
                if (pRow->property("gone").toBool()) return;   // 20261102 ZJH 等着删的旧行：不写
                commitSpins(strPos);                           // 20261102 ZJH 改过才写（commitSpins 自己判）
            });
            pSpins->addWidget(pSpin, 1);                          // 20261102 ZJH 三个数框均分宽度
        }
        pV->addLayout(pSpins);                                    // 20261102 ZJH 第三排摆上
        m_pLay->addWidget(pRow);                                  // 20261102 ZJH 这一行加进竖排
    }
}

// 20261102 ZJH 某个位置那一行（没有 / 等着删的 = 空）
QWidget* AsmRefPanel::rowOf(const QString& strPosition) const {
    QWidget* pRow = findChild<QWidget*>(QStringLiteral("ref_") + strPosition, Qt::FindDirectChildrenOnly);   // 20261102 ZJH 按名字找
    return (pRow && !pRow->property("gone").toBool()) ? pRow : nullptr;   // 20261102 ZJH 等着删的不算
}

// 20261102 ZJH 那一行第 nAxis 个数框
QDoubleSpinBox* AsmRefPanel::spinOf(const QString& strPosition, int nAxis) const {
    QWidget* pRow = rowOf(strPosition);   // 20261102 ZJH 那一行
    if (!pRow || nAxis < 0 || nAxis > 2) return nullptr;   // 20261102 ZJH 没有这一行或轴越界
    return pRow->findChild<QDoubleSpinBox*>(QLatin1String(kSpinNames[nAxis]));   // 20261102 ZJH 按名字找
}

// 20261102 ZJH 按此刻的引擎变量刷说明、数框与亮灭
void AsmRefPanel::refresh() {
    assembly::AsmVarsData v;   // 20261102 ZJH 此刻的引擎变量
    QString strOwner;          // 20261102 ZJH 它是谁的（这里用不上，只为凑参数）
    const bool bVars = m_hooks.fnVarsOf && m_hooks.fnVarsOf(m_strStation, &v, &strOwner);   // 20261102 ZJH 读得到 = 装配上了
    if (bVars) {   // 20261102 ZJH 评审 Spec a1：记下显示的这份是谁的
        if (m_bOwnerKnown && strOwner != m_strOwnerShown) {   // 20261102 ZJH 换过配方了：改了没写的数是旧那份的，作废
            m_setDirty.clear();      // 20261102 ZJH 不再写
            m_strPending.clear();    // 20261102 ZJH 停手计时等着的也作废
            m_pIdle->stop();         // 20261102 ZJH 停计时
        }
        m_strOwnerShown = strOwner;  // 20261102 ZJH 记下
        m_bOwnerKnown = true;        // 20261102 ZJH 记下过
    }
    const bool bHook = static_cast<bool>(m_hooks.fnSetReference);                          // 20261102 ZJH 设基准接上了
    const bool bFree = bVars && bHook && m_strBlocked.isEmpty();                            // 20261102 ZJH 能设
    // 20261102 ZJH 不能设时的原因：宿主的原因优先（向导「先建工位」比「没装配上」更说到点子上）
    const QString strWhyNot = !m_strBlocked.isEmpty() ? m_strBlocked
                            : !bHook ? tr("设基准没接上（无头或测试宿主）")
                            : tr("这个工位还没装配上：先按顶栏「启动」");
    for (QWidget* pRow : findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {   // 20261102 ZJH 逐行
        if (pRow->property("gone").toBool()) continue;   // 20261102 ZJH 等着删的旧行
        const QString strPos = pRow->property("position").toString();   // 20261102 ZJH 这一行的位置
        const assembly::AsmPosition* pPos = m_def.positionNamed(strPos);   // 20261102 ZJH 定义里这个位置
        assembly::AsmRefPose ref;   // 20261102 ZJH 这个位置的基准（按位置工位名找、核相机与定位方式）
        const bool bRef = bVars && pPos && assembly::asmRefOf(*pPos, v, &ref);   // 20261102 ZJH 有没有基准
        if (auto* pText = dynamic_cast<ElidedChip*>(pRow->findChild<QWidget*>(QStringLiteral("refText")))) {   // 20261102 ZJH ElidedChip 没有 Q_OBJECT：按 QWidget 找再转
            pText->setChipText(bRef ? tr("「%1」的基准：(%2, %3, %4°)").arg(strPos).arg(ref.dX, 0, 'f', 3).arg(ref.dY, 0, 'f', 3).arg(ref.dDeg, 0, 'f', 3)
                                    : tr("「%1」还没设基准（试跑与生产前要设）").arg(strPos));   // 20261102 ZJH 报出三个数，或说还没设
            pText->setToolTip(pText->chipText());   // 20261102 ZJH 悬停看全文
        }
        // 20261102 ZJH 数框：有基准、用户没改着、没在打字才填（改了没写的那一行留着用户的数）
        QList<QDoubleSpinBox*> lstSpins;   // 20261102 ZJH 这一行三个数框
        for (int k = 0; k < 3; ++k) lstSpins << pRow->findChild<QDoubleSpinBox*>(QLatin1String(kSpinNames[k]));   // 20261102 ZJH 按名字取
        bool bTyping = false;   // 20261102 ZJH 有一个在打字
        for (QDoubleSpinBox* p : lstSpins) bTyping = bTyping || (p && isTyping(p));   // 20261102 ZJH 逐个看
        if (bRef && !m_setDirty.contains(strPos) && !bTyping) {   // 20261102 ZJH 能填
            const double arrV[3] = {ref.dX, ref.dY, ref.dDeg};    // 20261102 ZJH 要填的三个数
            m_bFilling = true;                                    // 20261102 ZJH 程序在填：valueChanged 不算用户改动
            for (int k = 0; k < 3; ++k) {                         // 20261102 ZJH 逐个填
                if (lstSpins.at(k) && lstSpins.at(k)->value() != arrV[k]) lstSpins.at(k)->setValue(arrV[k]);   // 20261102 ZJH 同值不碰（不闪）
            }
            m_bFilling = false;                                   // 20261102 ZJH 填完
        }
        // 20261102 ZJH 按钮与数框：能设才亮；能点还原原说明，不能点说原因
        for (QWidget* w : pRow->findChildren<QWidget*>()) {
            if (!qobject_cast<QPushButton*>(w) && !qobject_cast<QDoubleSpinBox*>(w)) continue;   // 20261102 ZJH 只管按钮与数框
            w->setEnabled(bFree);   // 20261102 ZJH 能设才亮
            w->setToolTip(bFree ? w->property("tipNormal").toString() : strWhyNot);   // 20261102 ZJH 说明或原因
        }
    }
}

// 20261102 ZJH 用户改了某行的数：记下；换了一行就先把上一行写掉；开始停手计时
void AsmRefPanel::onSpinEdited(const QString& strPosition) {
    m_setDirty.insert(strPosition);   // 20261102 ZJH 改过了（刷新不覆盖它的数框）
    if (!m_strPending.isEmpty() && m_strPending != strPosition) {   // 20261102 ZJH 上一行还在等：先写掉它（一次只等一行）
        const QString strPrev = m_strPending;   // 20261102 ZJH 上一行
        m_strPending.clear();                   // 20261102 ZJH 摘下
        commitSpins(strPrev);                   // 20261102 ZJH 写
    }
    m_strPending = strPosition;   // 20261102 ZJH 等这一行
    m_pIdle->start();             // 20261102 ZJH 重新计时（还在改就一直往后推）
}

// 20261102 ZJH 把那一行三个数写成基准：改过才写
void AsmRefPanel::commitSpins(const QString& strPosition) {
    if (!m_setDirty.contains(strPosition)) return;   // 20261102 ZJH 没改过（离开数框也会发 editingFinished）：不写
    if (m_strPending == strPosition) {   // 20261102 ZJH 正等着停手计时：当场写掉，计时作废
        m_strPending.clear();            // 20261102 ZJH 摘下
        m_pIdle->stop();                 // 20261102 ZJH 停计时
    }
    m_setDirty.remove(strPosition);      // 20261102 ZJH 交出去了（成不成都按引擎现值重填）
    if (!rowOf(strPosition)) return;     // 20261102 ZJH 这一行没了
    setReference(strPosition, 2);        // 20261102 ZJH 按三个数框写
}

// 20261102 ZJH 按模式取位姿（0 当前这件 / 1 图像中心 / 2 三个数框）并经钩子写进去；结论发给宿主
void AsmRefPanel::setReference(const QString& strPosition, int nMode) {
    if (!m_hooks.fnSetReference || !m_hooks.fnVarsOf) return;   // 20261102 ZJH 钩子没接上：按钮本来灰着
    if (!m_strBlocked.isEmpty()) {                 // 20261102 ZJH 宿主不让设（停手计时到点时宿主可能刚忙起来）
        emit message(m_strBlocked, 2);             // 20261102 ZJH 警告级说原因
        refresh();                                 // 20261102 ZJH 数框回到引擎现值
        return;                                    // 20261102 ZJH 不设
    }
    assembly::AsmVarsData v;   // 20261102 ZJH 此刻的引擎变量
    QString strOwner;          // 20261102 ZJH 这份引擎变量是谁的（此刻的；交给运行时核对的是界面显示的那份，见下）
    if (!m_hooks.fnVarsOf(m_strStation, &v, &strOwner)) {   // 20261102 ZJH 读不到 = 没装配上
        emit message(tr("这个工位还没装配上：先按顶栏「启动」"), 3);   // 20261102 ZJH 错误级说怎么办
        refresh();                                                    // 20261102 ZJH 亮灭跟上
        return;                                                       // 20261102 ZJH 设不了
    }
    const assembly::AsmPosition* pPos = m_def.positionNamed(strPosition);   // 20261102 ZJH 这个位置
    if (!pPos) return;   // 20261102 ZJH 定义里没有（刚改了表）
    align::Pose pose;    // 20261102 ZJH 要设的基准
    QString strWhy;      // 20261102 ZJH 设不了的原因
    if (nMode == 0) {    // 20261102 ZJH 当前这件：最近一拍的对象位姿
        if (!assembly::asmReferenceFromLastShot(m_def, v, strPosition, &pose, &strWhy)) {   // 20261102 ZJH 取不到说原因
            emit message(strWhy, 3);   // 20261102 ZJH 错误级
            return;                    // 20261102 ZJH 设不了
        }
    } else if (nMode == 1) {   // 20261102 ZJH 图像中心（像素中心在整数坐标上：中心 = (宽 − 1) / 2）
        const QSize sz = m_hooks.fnImageSize ? m_hooks.fnImageSize(positionStationOf(*pPos)) : QSize();   // 20261102 ZJH 位置工位最近一帧的图幅
        if (sz.width() <= 0 || sz.height() <= 0) {   // 20261102 ZJH 还没有图
            emit message(tr("位置「%1」还没有图：先拍一次对象（或启动产线）").arg(strPosition), 3);   // 20261102 ZJH 叫用户先拍一次
            return;                                  // 20261102 ZJH 设不了
        }
        pose = align::Pose{(sz.width() - 1) / 2.0, (sz.height() - 1) / 2.0, 0.0};   // 20261102 ZJH 图像中心、角度 0
    } else {   // 20261102 ZJH 三个数框
        QDoubleSpinBox* pX = spinOf(strPosition, 0);   // 20261102 ZJH X 框
        QDoubleSpinBox* pY = spinOf(strPosition, 1);   // 20261102 ZJH Y 框
        QDoubleSpinBox* pA = spinOf(strPosition, 2);   // 20261102 ZJH 角度框
        if (!pX || !pY || !pA) return;                 // 20261102 ZJH 缺框
        pose = align::Pose{pX->value(), pY->value(), pA->value()};   // 20261102 ZJH 三个框的数
        assembly::AsmRefPose cur;   // 20261102 ZJH 现在的基准
        if (assembly::asmRefOf(*pPos, v, &cur) && samePose(pose, align::Pose{cur.dX, cur.dY, cur.dDeg})) {   // 20261102 ZJH 和现在的一样（改了又改回去）
            refresh();   // 20261102 ZJH 不写：不进撤销栈、不记审计
            return;      // 20261102 ZJH 没变
        }
    }
    // 20261102 ZJH 评审 Spec a1：交界面显示的那份 owner（换过配方、界面还没刷到时运行时拒，不往新配方里写）；没记下过才用此刻的
    const QString strOwnerToSend = m_bOwnerKnown ? m_strOwnerShown : strOwner;
    if (!m_hooks.fnSetReference(m_strStation, strOwnerToSend, strPosition, pose, &strWhy)) {   // 20261102 ZJH 写进显示的这份，失败说原因
        emit message(tr("没设上：%1").arg(strWhy), 3);   // 20261102 ZJH 错误级
    } else {   // 20261102 ZJH 设上了
        emit message(tr("「%1」的基准设为 (%2, %3, %4°)").arg(strPosition).arg(pose.dX, 0, 'f', 3).arg(pose.dY, 0, 'f', 3).arg(pose.dDeg, 0, 'f', 3), 1);   // 20261102 ZJH 成功级报出设的数
        emit referenceChanged();   // 20261102 ZJH 宿主刷试跑门、卡片角标
    }
    refresh();   // 20261102 ZJH 说明与数框按引擎现值重填（没设上的数框回到原值）
}

// 20261102 ZJH 位置工位名：表里写了用它，没写按装配工位名拼（同向导 positionStationOf）
QString AsmRefPanel::positionStationOf(const assembly::AsmPosition& p) const {
    return assembly::positionStationOf(m_strStation, p);   // 20261102 ZJH 评审：拼法收在 AsmTrunk 一处
}

// 20261102 ZJH 用例口子：那一行的基准说明
QString AsmRefPanel::rowText(const QString& strPosition) const {
    QWidget* pRow = rowOf(strPosition);   // 20261102 ZJH 那一行
    auto* pText = pRow ? dynamic_cast<ElidedChip*>(pRow->findChild<QWidget*>(QStringLiteral("refText"))) : nullptr;   // 20261102 ZJH 说明那一格
    return pText ? pText->chipText() : QString();   // 20261102 ZJH 交回全文
}

// 20261102 ZJH 用例口子：按「设为基准（当前这件）」0 /「用图像中心」1
bool AsmRefPanel::pressUi(const QString& strPosition, int nMode) {
    QWidget* pRow = rowOf(strPosition);   // 20261102 ZJH 那一行
    if (!pRow || nMode < 0 || nMode > 1) return false;   // 20261102 ZJH 没有这一行或模式越界
    auto* b = pRow->findChild<QPushButton*>(nMode == 0 ? QStringLiteral("refLast") : QStringLiteral("refCenter"));   // 20261102 ZJH 那颗按钮
    if (!b || !b->isEnabled()) return false;   // 20261102 ZJH 没有或灰着
    b->click();    // 20261102 ZJH 与点按钮同一条路
    return true;   // 20261102 ZJH 按到了
}

// 20261102 ZJH 用例口子：三个数框敲数再离开（与用户敲完按 Tab 同一条路）
bool AsmRefPanel::typeSpinsUi(const QString& strPosition, double dX, double dY, double dDeg) {
    const double arrV[3] = {dX, dY, dDeg};   // 20261102 ZJH 依次要敲的数
    for (int k = 0; k < 3; ++k) {            // 20261102 ZJH 逐框敲
        QDoubleSpinBox* p = spinOf(strPosition, k);   // 20261102 ZJH 这个框
        if (!p || !p->isEnabled()) return false;      // 20261102 ZJH 没有或灰着
        p->setValue(arrV[k]);                          // 20261102 ZJH 改数（发 valueChanged：记成用户改动）
    }
    emit spinOf(strPosition, 2)->editingFinished();   // 20261102 ZJH 离开最后一个框：与用户按 Tab 同一条路
    return true;   // 20261102 ZJH 敲完了
}

// 20261102 ZJH 用例口子：只改一个框不离开（等停手计时）
bool AsmRefPanel::nudgeSpinUi(const QString& strPosition, int nAxis, double dValue) {
    QDoubleSpinBox* p = spinOf(strPosition, nAxis);   // 20261102 ZJH 那个框
    if (!p || !p->isEnabled()) return false;          // 20261102 ZJH 没有或灰着
    p->setValue(dValue);                              // 20261102 ZJH 改数
    return true;                                      // 20261102 ZJH 改了
}

// 20261102 ZJH 用例口子：只离开数框（发 editingFinished，不改数）
bool AsmRefPanel::leaveSpinUi(const QString& strPosition) {
    QDoubleSpinBox* p = spinOf(strPosition, 0);   // 20261102 ZJH 第一个框
    if (!p || !p->isEnabled()) return false;      // 20261102 ZJH 没有或灰着
    emit p->editingFinished();                    // 20261102 ZJH 与用户 Tab 出去同一条路
    return true;                                  // 20261102 ZJH 离开了
}

// 20261102 ZJH 用例口子：那一行的数框能不能改
bool AsmRefPanel::spinsEnabled(const QString& strPosition) const {
    QDoubleSpinBox* p = spinOf(strPosition, 0);   // 20261102 ZJH 看第一个（三个同亮同灭）
    return p && p->isEnabled();                   // 20261102 ZJH 有且亮着
}

}  // namespace quartz::ui
