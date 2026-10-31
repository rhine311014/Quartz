// 20261026 ZJH P2-c3 图像源页的相机区（见头文件）
#include "SourceCameraPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "Solution.h"   // 20261026 ZJH 方案（相机参数的方案值）
#include "Theme.h"      // 20261026 ZJH 评审 I3：页脚出错标红（取 NG 文字色，同设备窗口）
#include "ThemedStyle.h"   // 20261028 ZJH P3-e 评审（审核 V18）：出错红字登记成跟主题

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：上面放各行的容器，下面是页脚，并备好停手计时器
SourceCameraPanel::SourceCameraPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pL = new QVBoxLayout(this);      // 20261026 ZJH 上：各行；下：页脚
    pL->setContentsMargins(uiTokens().nSpace3, 0, uiTokens().nSpace3, uiTokens().nSpace2);  // 20261026 ZJH 与上面的说明文字左边对齐（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(10, 0, 10, 6)）
    m_pRows = new QWidget(this);           // 20261026 ZJH 各行的容器
    m_pGrid = new QGridLayout(m_pRows);    // 20261026 ZJH 四列：名字 / 曝光 / 增益 /（像素当量那一行的按钮）
    m_pGrid->setContentsMargins(0, 0, 0, 0);                    // 20261031 ZJH 网格贴边，留白由外层给
    pL->addWidget(m_pRows);                // 20261031 ZJH 各行排在最上面
    m_pLblStatus = new QLabel(this);       // 20261026 ZJH 页脚
    m_pLblStatus->setObjectName(QStringLiteral("srcStatus"));   // 20261026 ZJH 用例按名字找
    m_pLblStatus->setWordWrap(true);       // 20261026 ZJH 原因可能长
    pL->addWidget(m_pLblStatus);           // 20261031 ZJH 页脚排在各行下面
    pL->addStretch(1);   // 20261026 ZJH 靠上排（页下面多出来的高留白）
    m_pTimer = new QTimer(this);           // 20261026 ZJH 评审 I2：停手 0.3 s 再交（拖箭头、滚轮每一下都下发相机会卡、也刷爆审计）
    m_pTimer->setSingleShot(true);         // 20261031 ZJH 只响一次，每次改值重新计时
    m_pTimer->setInterval(300);            // 20261031 ZJH 停手 300 毫秒后交
    connect(m_pTimer, &QTimer::timeout, this, &SourceCameraPanel::flushPending);   // 20261026 ZJH 到点交
}

// 20261031 ZJH 把停手中记下的那一次改值交给编辑器
void SourceCameraPanel::flushPending() {
    m_pTimer->stop();                    // 20261026 ZJH 不管谁叫的：表停
    if (!m_pending.bValid) return;       // 20261026 ZJH 没有停手中的
    const Pending p = m_pending;         // 20261026 ZJH 先拷出来再清（交出去的那一下里可能又改值）
    m_pending = Pending();               // 20261031 ZJH 清掉记账，交出去的那一下里再改值也不会丢
    emit featureEdited(p.strCamera, p.strKey, p.strValue);   // 20261026 ZJH 交编辑器写
}

// 20261031 ZJH 建一个相机参数的数值框：按相机此刻的值与范围摆好，改值停手后交出
QDoubleSpinBox* SourceCameraPanel::makeFeatureSpin(const QString& strCamera, const QString& strKey, const QString& strObjPrefix, int nDecimals,
                                                  const QString& strSuffix, bool bEditable, const vision::Solution& sol, const SourceCameraHooks& hooks) {
    auto* pSpin = new QDoubleSpinBox(m_pRows);           // 20261026 ZJH 数值框
    pSpin->setObjectName(strObjPrefix + strCamera);      // 20261026 ZJH 用例按名字找（srcExposure:相机 / srcGain:相机）
    pSpin->setDecimals(nDecimals);                       // 20261026 ZJH 曝光整数 µs、增益 0.1 dB
    pSpin->setSuffix(strSuffix);                         // 20261026 ZJH 单位
    pSpin->setKeyboardTracking(false);   // 20261026 ZJH 手打的数回车 / 离开才交（不按每个字下发相机）
    vision::FeatureInfo fi;              // 20261026 ZJH 相机此刻
    QString strErr;                      // 20261026 ZJH 读不回的原因（提示里说）
    const bool bLive = hooks.fnFeatureInfo && hooks.fnFeatureInfo(strCamera, strKey, &fi, &strErr);   // 20261026 ZJH 相机开着、认这个键
    // 20261026 ZJH 范围：相机给了用相机的，没给放宽（读不回时本来就灰着）
    const double dMin = (bLive && fi.bHasRange) ? fi.dMin : 0.0;
    const double dMax = (bLive && fi.bHasRange) ? fi.dMax : 1.0e9;  // 20261031 ZJH 上限：相机给了用相机的，否则放宽
    pSpin->setRange(dMin, dMax);  // 20261031 ZJH 套用范围
    // 20261026 ZJH 评审 N4：步进用相机的；没给时曝光 100 µs、增益 0.5 dB 一步（1 µs 一步在箭头上没有意义）
    const double dStep = (bLive && fi.dInc > 0.0) ? fi.dInc : (strKey == QLatin1String("ExposureTime") ? 100.0 : 0.5);
    pSpin->setSingleStep(dStep);  // 20261031 ZJH 套用步进
    const QString strValue = bLive ? fi.strValue : solutionCameraFeature(sol, strCamera, strKey);   // 20261026 ZJH 此刻的值：相机优先、读不回用方案值
    bool bNum = false;                                          // 20261026 ZJH 是不是数
    const double dValue = strValue.toDouble(&bNum);             // 20261026 ZJH 按数读
    if (bNum) pSpin->setValue(dValue);                          // 20261026 ZJH 摆上（还没接信号：不算用户改）
    const bool bWritable = fi.strAccess.isEmpty() || fi.strAccess.contains(QLatin1Char('w'));   // 20261026 ZJH 只读节点（自动曝光开着）不让改
    const bool bInPlan = sol.cameras.contains(strCamera);       // 20261026 ZJH 方案里有这台（缺省模拟相机没有）
    // 20261026 ZJH 评审 I1：能改 = 有权限且调机态 + 相机开着认这个键 + 可写 + 方案里有这台 + 接了下发钩子（相机没开只能写方案、下次打开生效：那一种去设备窗口改）
    pSpin->setEnabled(bEditable && bLive && bNum && bWritable && bInPlan && static_cast<bool>(hooks.fnApplyLive));
    if (!bLive) {   // 20261026 ZJH 读不回：说去哪改
        // 20261031 ZJH 读不回时说去哪改，有原因就附上
        pSpin->setToolTip(tr("相机此刻读不回（没开 / 不认这个参数）：显示的是方案里的值；只改方案（下次打开生效）在顶栏「设备」里改%1")
                              .arg(strErr.isEmpty() ? QString() : tr("（%1）").arg(strErr)));
    } else if (!bWritable) {  // 20261031 ZJH 相机说这个参数此刻只读
        pSpin->setToolTip(tr("相机说这个参数此刻只读（自动模式开着？）"));  // 20261031 ZJH 提示多半是自动模式开着
    } else if (!bInPlan) {  // 20261031 ZJH 方案里没有这台相机
        pSpin->setToolTip(tr("相机 %1 没写进方案（是缺省模拟相机）：先在顶栏「设备」里把它加入方案").arg(strCamera));                // 20261031 ZJH 提示先去设备窗口把它加进方案
    }
    const bool bInt = bLive && fi.strType.compare(QLatin1String("int"), Qt::CaseInsensitive) == 0;   // 20261026 ZJH 评审 N4：整型节点按整数交（不交「3.0」）
    // 20261026 ZJH 值都填好了才接信号（填值不算用户改）。评审 I2：改值先记下、停手 0.3 s 再交；换了参数先把上一个交掉
    connect(pSpin, &QDoubleSpinBox::valueChanged, this, [this, strCamera, strKey, nDecimals, bInt](double d) {
        if (m_pending.bValid && (m_pending.strCamera != strCamera || m_pending.strKey != strKey)) flushPending();   // 20261026 ZJH 换了参数
        m_pending.bValid = true;            // 20261026 ZJH 记下这一下
        m_pending.strCamera = strCamera;    // 20261031 ZJH 记下是哪台相机
        m_pending.strKey = strKey;          // 20261031 ZJH 记下是哪个参数
        m_pending.strValue = bInt ? QString::number(qRound64(d)) : QString::number(d, 'f', nDecimals);   // 20261026 ZJH 文本
        m_pTimer->start();                  // 20261026 ZJH 重新计时
    });
    connect(pSpin, &QDoubleSpinBox::editingFinished, this, &SourceCameraPanel::flushPending);   // 20261026 ZJH 回车 / 离开：当场交
    return pSpin;   // 20261026 ZJH 交回
}

// 20261031 ZJH 按编辑器给的一份重摆整页：相机行、像素当量行与图像源读哪台
void SourceCameraPanel::setModel(const Model& model, const vision::Solution& sol, const SourceCameraHooks& hooks) {
    flushPending();                    // 20261026 ZJH 停手中的先交掉（换工位 / 重摆不丢那一下）
    m_strStation = model.strStation;   // 20261026 ZJH 「去标定…」带出去的工位
    // 20261026 ZJH 整块换掉旧行：可能正是旧行里某个控件的信号走到这里（改完刷新），同步删会删在它自己的信号里——延后删
    QWidget* pOld = m_pRows;           // 20261026 ZJH 旧的一批
    m_pRows = new QWidget(this);       // 20261026 ZJH 新的一批
    m_pGrid = new QGridLayout(m_pRows);  // 20261031 ZJH 新一批的网格
    m_pGrid->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 网格贴边
    if (auto* pL = qobject_cast<QVBoxLayout*>(layout())) pL->insertWidget(0, m_pRows);   // 20261026 ZJH 摆在页脚上面
    // 20261031 ZJH 有旧的一批：藏起、摘下、延后删
    if (pOld) {
        pOld->hide();               // 20261026 ZJH 先藏
        pOld->setParent(nullptr);   // 20261026 ZJH 摘下来：延后删之前它不再算本页的孩子（找控件不会找到旧的一批）
        pOld->deleteLater();        // 20261026 ZJH 回到事件循环再删（可能正是它的信号走到这里）
    }
    if (model.strStation.isEmpty()) return;   // 20261026 ZJH 评审 N2：没打开工位——什么都不画
    int nRow = 0;   // 20261026 ZJH 行号
    if (!model.lstCameras.isEmpty()) {   // 20261026 ZJH 表头
        m_pGrid->addWidget(new QLabel(tr("相机"), m_pRows), nRow, 0);  // 20261031 ZJH 表头：相机
        m_pGrid->addWidget(new QLabel(tr("曝光"), m_pRows), nRow, 1);  // 20261031 ZJH 表头：曝光
        m_pGrid->addWidget(new QLabel(tr("增益"), m_pRows), nRow, 2);  // 20261031 ZJH 表头：增益
        ++nRow;   // 20261026 ZJH 下一行
    }
    for (int i = 0; i < model.lstCameras.size(); ++i) {   // 20261026 ZJH 每台相机一行
        const QString& strCam = model.lstCameras.at(i);   // 20261026 ZJH 这台
        const QString strName = (i == 0 && model.lstCameras.size() > 1) ? tr("%1（主）").arg(strCam) : strCam;   // 20261026 ZJH 多相机时标出主帧那台
        m_pGrid->addWidget(new QLabel(strName, m_pRows), nRow, 0);  // 20261031 ZJH 第一列：相机名
        // 20261031 ZJH 曝光框，整数微秒
        QDoubleSpinBox* pExp = makeFeatureSpin(strCam, QStringLiteral("ExposureTime"), QStringLiteral("srcExposure:"), 0, tr(" µs"), model.bEditCamera, sol, hooks);
        // 20261031 ZJH 增益框，一位小数分贝
        QDoubleSpinBox* pGain = makeFeatureSpin(strCam, QStringLiteral("Gain"), QStringLiteral("srcGain:"), 1, tr(" dB"), model.bEditCamera, sol, hooks);
        m_pGrid->addWidget(pExp, nRow, 1);    // 20261026 ZJH 曝光
        m_pGrid->addWidget(pGain, nRow, 2);   // 20261026 ZJH 增益
        ++nRow;   // 20261026 ZJH 下一台
    }
    // 20261026 ZJH 像素当量：工位一份（工位标定文件的 mm/px），只读 +「去标定…」；评审 N3：配了标定文件却是 0 = 没装载（工位没起来 / 文件坏了）
    QString strPx;   // 20261026 ZJH 像素当量那一句
    // 20261031 ZJH 有像素当量：写数值
    if (model.dMmPerPixel > 0.0) strPx = tr("像素当量：%1 mm/px（工位标定）").arg(model.dMmPerPixel, 0, 'g', 6);
    // 20261031 ZJH 配了标定文件却是 0：没装载
    else if (model.bCalibConfigured) strPx = tr("像素当量：标定文件没装载（工位没起来，或文件坏了）");
    else strPx = tr("像素当量：没标定");  // 20261031 ZJH 没配标定
    auto* pPx = new QLabel(strPx, m_pRows);              // 20261026 ZJH 只读
    pPx->setObjectName(QStringLiteral("srcPixelSize"));  // 20261026 ZJH 用例按名字找
    m_pGrid->addWidget(pPx, nRow, 0, 1, 2);              // 20261031 ZJH 像素当量占前两列
    auto* pCalib = new QPushButton(tr("去标定…"), m_pRows);  // 20261031 ZJH 「去标定」按钮
    pCalib->setObjectName(QStringLiteral("srcCalib"));   // 20261026 ZJH 用例按名字找
    pCalib->setEnabled(model.bCanCalib);                 // 20261026 ZJH 评审 I5：调机态 + 标定权限（同顶栏「标定」）
    const QString strSt = model.strStation;   // 20261026 ZJH 按下时的工位
    connect(pCalib, &QPushButton::clicked, this, [this, strSt] { emit calibRequested(strSt); });   // 20261026 ZJH 交编辑器（组合根再过一遍闸）
    m_pGrid->addWidget(pCalib, nRow, 2);      // 20261031 ZJH 按钮放第三列
    ++nRow;   // 20261026 ZJH 下一行
    // 20261026 ZJH 每个图像源读哪台（下拉第一项 = 空 = 第一台）：多相机工位都列；评审 I6：单相机工位里配了一个不在工位相机里的名字也列（运行时找不到帧，要看得见）
    for (const auto& src : model.vecSources) {
        const bool bStray = !src.second.isEmpty() && !model.lstCameras.contains(src.second);   // 20261026 ZJH 配错的名字
        if (model.lstCameras.size() <= 1 && !bStray) continue;   // 20261026 ZJH 单相机且没配错：不列
        // 20261031 ZJH 第一列：「某图像源 读」
        m_pGrid->addWidget(new QLabel(tr("%1 读").arg(src.first), m_pRows), nRow, 0);
        auto* pCombo = new QComboBox(m_pRows);   // 20261026 ZJH 读哪台
        pCombo->setObjectName(QStringLiteral("srcCamFor:") + src.first);   // 20261026 ZJH 用例按名字找
        pCombo->addItem(model.lstCameras.isEmpty() ? tr("第一台") : tr("第一台（%1）").arg(model.lstCameras.first()), QString());   // 20261026 ZJH 空 = 主帧
        for (const QString& strCam : model.lstCameras) pCombo->addItem(strCam, strCam);   // 20261026 ZJH 工位相机
        const int nAt = src.second.isEmpty() ? 0 : pCombo->findData(src.second);   // 20261026 ZJH 此刻选的
        if (nAt < 0) pCombo->addItem(tr("%1（不在工位相机里）").arg(src.second), src.second);   // 20261026 ZJH 配错的名字照样列出来（看得见）
        pCombo->setCurrentIndex(nAt < 0 ? pCombo->count() - 1 : nAt);   // 20261026 ZJH 摆上（还没接信号：不算用户改）
        pCombo->setEnabled(model.bEditSource && !model.setLockedSources.contains(src.first));   // 20261026 ZJH 评审 I6：改参数权限、没锁
        const QString strNode = src.first;   // 20261026 ZJH 这个图像源
        connect(pCombo, &QComboBox::currentIndexChanged, this, [this, pCombo, strNode](int) {   // 20261026 ZJH 选好了才接（同数值框）
            emit sourceCameraChosen(strNode, pCombo->currentData().toString());   // 20261026 ZJH 交编辑器改参
        });
        m_pGrid->addWidget(pCombo, nRow, 1, 1, 2);  // 20261031 ZJH 下拉占后两列
        ++nRow;   // 20261026 ZJH 下一个图像源
    }
}

// 20261031 ZJH 设页脚一句，出错时用红字
void SourceCameraPanel::setStatus(const QString& strText, bool bError) {
    m_pLblStatus->setText(strText);   // 20261026 ZJH 这一句
    // 20261026 ZJH 评审 I3：出错标红（取 NG 文字色，同设备窗口的页脚）；其余跟主题
    // 20261028 ZJH P3-e 评审（审核 V18）：登记成跟主题（原来烘死当时的令牌色）
    if (bError) bindThemedColor(m_pLblStatus, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pLblStatus);   // 20261028 ZJH 没出错：清掉行内样式（回落常规字色）
}

QString SourceCameraPanel::statusText() const { return m_pLblStatus->text(); }   // 20261026 ZJH 页脚此刻

}   // namespace quartz::ui
