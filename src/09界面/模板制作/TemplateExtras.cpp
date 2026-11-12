// 20261111 ZJH S3：模板页的「更多」会话（见 TemplateExtras.h 头注）。语义逐项照 NodeSetupWindow 里的宿主逻辑搬：
// onExportTemplate → exportBundle、onImportTemplate → importBundle、onStandardShape → applyStandardShape、
// refreshModelPage 里的体检 → health、onModelSuggest → suggestBox、refreshTemplatePane 里喂金字塔层 → levels。
#include "TemplateExtras.h"
#include "TemplatePageController.h"

#include "ModelSuggest.h"      // suggestModelRoi
#include "PathExpand.h"        // abi::expandEnv
#include "Paths.h"             // foundation::Paths::recipes（钩子没给 recipes 目录时的退路）
#include "Solution.h"          // 读 / 写方案
#include "TemplateArtifacts.h" // loadModelContoursByLevel
#include "TemplateBundle.h"    // canExportTemplate / exportTemplate / 多模板存包 / readTemplateBundle
#include "TemplateEntries.h"   // templateFileSafe（文件框起始目录里的节点名净化）
#include "ToolRegistry.h"      // 参数规格

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace quartz::ui {

namespace {
// 20261111 ZJH recipes 下的相对路径 → 绝对路径（同控制器的 absUnder：先展开环境变量，已是绝对路径原样）
QString absUnderRecipes(const QString& strRecipesDir, const QString& strRel) {
    const QString s = abi::expandEnv(strRel);   // 20261111 ZJH 先展开路径里的环境变量
    return QDir::isAbsolutePath(s) ? s : QDir(strRecipesDir).filePath(s);   // 20261111 ZJH 已是绝对路径就原样，否则接在 recipes 目录下
}
}   // namespace

// 20261111 ZJH 构造：只记持有者
TemplateExtras::TemplateExtras(TemplatePageController* pCtl) : QObject(nullptr), m_pCtl(pCtl) {
    if (!pCtl) return;   // 20261111 ZJH 没有持有者：不接线
    // 20261111 ZJH S3c（评审建议 3）：装包留在右栏的警告——换条目、撤销 / 重做、换方案时作废（下一次装包 / 标准形状在各自入口清）
    connect(pCtl, &TemplatePageController::entrySwitched, this, [this] { clearWarning(); });
    connect(pCtl, &TemplatePageController::restoredByUndo, this, [this] { clearWarning(); });
    connect(pCtl, &TemplatePageController::draftRestoredByUndo, this, [this] { clearWarning(); });
    connect(pCtl, &TemplatePageController::solutionReset, this, [this] { clearWarning(); });
}

// 20261111 ZJH S3c：清掉装包留下的右栏警告
void TemplateExtras::clearWarning() {
    m_strWarn.clear();      // 20261111 ZJH 警告文字
    m_strWarnKey.clear();   // 20261111 ZJH 它属于哪一条
}

// 20261111 ZJH 析构：成员（HALCON 对象、容器）自己收
TemplateExtras::~TemplateExtras() = default;

// 20261111 ZJH 提示一句：走控制器的提示行（页面转给宿主底栏）
void TemplateExtras::say(const QString& strText, int nLevel) const {
    if (m_pCtl) emit m_pCtl->message(strText, nLevel);   // 20261111 ZJH 没有持有者就不说
}

// 20261111 ZJH 文件框起始目录：<recipes>/templates（同窗口：现场多半不知道该存哪，给一个方案目录底下的位置，随方案一起被备份走）
QString TemplateExtras::bundleStartDir() const {
    // 20261111 ZJH recipes 目录：钩子给的，没给退回全局的
    const QString strRecipes = (m_pCtl && !m_pCtl->hooks().strRecipesDir.isEmpty()) ? m_pCtl->hooks().strRecipesDir : foundation::Paths::recipes();
    return strRecipes + QStringLiteral("/templates");   // 20261111 ZJH 模板根目录
}

// ---------------------------------------------------------------- 模板包

// 20261111 ZJH 能不能存：模板类；单份看纯逻辑层（有参考图且文件在），多模板的某一份看这一份自己的参考图（评审 I10：不再整条拒绝）
bool TemplateExtras::exportCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));                      // 20261111 ZJH 没选中
    if (pE->eKind != TrainKind::Template) return fail(tr("这一条不是模板类，没有模板包可存"));   // 20261111 ZJH 训练集 / 交付包 / 几何定位没有模板包
    QString strWhyNot;   // 20261111 ZJH 纯逻辑层给的原因
    const QString strRecipes = m_pCtl->hooks().strRecipesDir;   // 20261111 ZJH recipes 目录（用例里与全局路径不同）
    const bool bOk = pE->nTemplate >= 0
                         ? canExportTemplateItem(m_pCtl->solution(), m_pCtl->registry(), pE->strStation, pE->strNode, pE->nTemplate, &strWhyNot, strRecipes)
                         : canExportTemplate(m_pCtl->solution(), m_pCtl->registry(), pE->strStation, pE->strNode, &strWhyNot, strRecipes);
    if (!bOk) return fail(strWhyNot);   // 20261111 ZJH 没建过模 / 参考图文件不在
    return true;   // 20261111 ZJH 能存
}

// 20261111 ZJH 能不能装：模板类、训练 / 回测不在途、不是现场改模板（只用当前帧）
bool TemplateExtras::importCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));
    if (pE->eKind != TrainKind::Template) return fail(tr("这一条不是模板类，没有模板包可装"));
    if (m_pCtl->currentFrameOnly()) return fail(tr("现场改模板只用当前帧，不能装模板包"));   // 20261111 ZJH 评审 S5：提前灰并说原因（装进来要换图）
    if (m_pCtl->busy()) return fail(tr("正在训练 / 回测，等它跑完"));   // 20261111 ZJH 在途的训练回来会盖掉装进来的草稿
    return true;
}

// 20261111 ZJH 存模板包：选文件夹 → 导出。不写方案（没有撤销可记）；不能存时说原因
bool TemplateExtras::exportBundle() {
    QString strWhy;   // 20261111 ZJH 不能存的原因
    if (!exportCapable(&strWhy)) {   // 20261111 ZJH 先问能不能存（同窗口：先 canExportTemplate）
        say(strWhy, 2);
        return false;
    }
    if (!m_pCtl->hooks().fnPickBundleDir) {   // 20261111 ZJH 宿主没接选文件夹框（无头 / 老用例）
        say(tr("这里没法选文件夹（宿主没接选文件夹框）"), 3);
        return false;
    }
    const TemplateEntry e = *m_pCtl->current();   // 20261111 ZJH 拷一份条目（文件框开着时清单可能重列）
    const bool bDraftDirty = m_pCtl->draft().dirty();   // 20261111 ZJH 评审 S4：存的是线上那一份，草稿里没训练的改动不在里面
    QDir().mkpath(bundleStartDir());              // 20261111 ZJH 先建好模板根目录，文件框才能落在那里（同窗口）
    // 20261111 ZJH 缺省落在模板根目录下以节点名（多模板再接模板名）命名；名字里的路径分隔符等先净化（评审 未证实项 12：文件框起始路径不拼出越界的路径）
    const QString strDefaultName = templateFileSafe(e.nTemplate >= 0 ? e.strNode + QLatin1Char('.') + e.strTemplate : e.strNode);
    const QString strDir = m_pCtl->hooks().fnPickBundleDir(true, bundleStartDir() + QLatin1Char('/') + strDefaultName);
    if (strDir.isEmpty()) return false;           // 20261111 ZJH 用户取消
    // 20261111 ZJH S3c（评审建议 5）：文件框开着时清单可能变了（删掉前面的一份、改名、换方案）——多模板按序号取份，序号移位会存成另一份；
    // 框关了核一遍选中的还是原来那一条（键与序号都对得上），否则作罢并提示，什么都不写
    const TemplateEntry* pNowE = m_pCtl->current();
    if (!pNowE || pNowE->key() != e.key() || pNowE->nTemplate != e.nTemplate) {
        say(tr("存模板包作罢：文件框开着期间选中的模板变了，请重新选一条再存"), 2);
        return false;
    }
    QString strErr;   // 20261111 ZJH 存失败的原因
    const QString strRecipes = m_pCtl->hooks().strRecipesDir;   // 20261111 ZJH recipes 目录
    const bool bOk = e.nTemplate >= 0 ? exportTemplateItem(m_pCtl->solution(), m_pCtl->registry(), e.strStation, e.strNode, e.nTemplate, strDir, &strErr, strRecipes)
                                      : exportTemplate(m_pCtl->solution(), m_pCtl->registry(), e.strStation, e.strNode, strDir, &strErr, strRecipes);
    if (!bOk) {
        say(strErr, 3);   // 20261111 ZJH 目录建不出来（不可写）等：提示行说原因
        return false;
    }
    say(bDraftDirty ? tr("模板已存到 %1（草稿里没训练的改动没有存进去：存的是线上那一份）").arg(strDir) : tr("模板已存到 %1").arg(strDir), bDraftDirty ? 2 : 1);   // 20261111 ZJH 说存到了哪里
    return true;
}

// 20261111 ZJH 装模板包（R1）：权限 → 工位闸 → 停防抖重训 → 文件框 → 读包 → 草稿 + 换图 → 自动训练
bool TemplateExtras::importBundle() {
    QString strWhy;   // 20261111 ZJH 不能装的原因
    if (!importCapable(&strWhy)) {
        say(strWhy, 2);
        return false;
    }
    const TemplateEntry e = *m_pCtl->current();   // 20261111 ZJH 拷一份条目（权限框 / 文件框开着时清单可能重列）
    if (!m_pCtl->permitEntry(e)) return false;    // 20261111 ZJH 没权限 / 框开着时这一条没了：控制器已说原因
    const QString strMismatch = m_pCtl->contextMismatchWhy();   // 20261111 ZJH 评审 I9：工作台工位与这一条对不上：不动图、不动草稿、不训
    if (!strMismatch.isEmpty()) {
        say(strMismatch, 2);
        return false;
    }
    if (!m_pCtl->hooks().fnPickBundleDir) {
        say(tr("这里没法选文件夹（宿主没接选文件夹框）"), 3);
        return false;
    }
    const bool bRetrainWas = m_pCtl->suspendRetrain();   // 20261111 ZJH 评审 I3：文件框开着期间别让防抖重训到点开训（装入后会被训练结果盖掉）
    const QString strDir = m_pCtl->hooks().fnPickBundleDir(false, bundleStartDir());   // 20261111 ZJH 文件框从模板根目录开始
    if (strDir.isEmpty()) {   // 20261111 ZJH 用户取消：补上停掉的防抖
        m_pCtl->resumeRetrain(bRetrainWas);
        return false;
    }
    // 20261111 ZJH 框关了再判一次：框开着时条目换了 / 训练起了——作罢并说原因，不往别处写
    const TemplateEntry* pNow = m_pCtl->current();
    if (!pNow || pNow->key() != e.key() || m_pCtl->busy()) {
        say(tr("装模板包作罢：文件框开着期间选中的模板变了或训练已经开始，请重新选一条再装"), 2);
        m_pCtl->resumeRetrain(bRetrainWas);
        return false;
    }
    clearWarning();          // 20261111 ZJH S3c：下一次装包：上一次留下的警告作废
    BundleContent content;   // 20261111 ZJH 包的内容
    QString strErr;          // 20261111 ZJH 读不进的原因（不像模板包 / 版本 / 类型对不上 / 缺参考图）
    if (!readTemplateBundle(m_pCtl->registry(), e.strToolType, strDir, &content, &strErr)) {
        say(strErr, 3);   // 20261111 ZJH 读不进：什么都没动
        m_pCtl->resumeRetrain(bRetrainWas);
        return false;
    }
    QStringList lstNotApplied;   // 20261111 ZJH 包里有、但装不进这一条的参数
    const QString strBundleName = QFileInfo(strDir).fileName();   // 20261111 ZJH 包的文件夹名（图的来历里说）
    if (!m_pCtl->installBundle(content, tr("模板包参考图：%1").arg(strBundleName), QStringLiteral("模板包参考图 %1").arg(strBundleName), &lstNotApplied)) {   // i18n: skip（版本说明数据照旧中文）
        m_pCtl->resumeRetrain(bRetrainWas);
        return false;   // 20261111 ZJH 没装成：控制器已说原因
    }
    // 20261111 ZJH 评审 S6：「部分参数被跳过」留在右栏一行警告（提示行会被随后的训练提示冲掉）
    QStringList lstSkipped = content.lstSkipped;
    lstSkipped << lstNotApplied;
    lstSkipped.removeDuplicates();
    m_strWarn = lstSkipped.isEmpty() ? QString() : tr("模板包里有 %1 个参数没有装进来（这个工具不认 / 这一份用不上）：%2").arg(lstSkipped.size()).arg(lstSkipped.join(tr("、")));
    m_strWarnKey = e.key();
    // 20261111 ZJH 自动走页面的训练链（候选 → 回测 → 版本）；训练被拒（权限 / 没图 / 在忙）时图与草稿留着，控制器已说原因，由人处理
    if (!m_pCtl->train()) return false;
    say(tr("模板包已放进草稿并开始训练（包里的参考图当训练图；训练通过后留一个版本，不覆盖任何现有文件）"), 0);
    return true;
}

// 20261111 ZJH 装包留下的右栏警告：只在那一条条目上有效
QString TemplateExtras::importWarning() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;
    return (pE && pE->key() == m_strWarnKey) ? m_strWarn : QString();
}

// ---------------------------------------------------------------- 标准形状

// 20261111 ZJH 能不能做标准形状：模板类、训练 / 回测不在途、不是现场改模板
bool TemplateExtras::shapeCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));
    if (pE->eKind != TrainKind::Template) return fail(tr("这一条不是模板类，不能用标准形状建模"));
    if (m_pCtl->currentFrameOnly()) return fail(tr("现场改模板只用当前帧，不能用标准形状建模"));   // 20261111 ZJH 评审 S5：提前灰并说原因
    if (m_pCtl->busy()) return fail(tr("正在训练 / 回测，等它跑完"));
    return true;
}

// 20261111 ZJH 标准形状：合成图当训练图 + 模型框进草稿 + 开训练（窗口：合成图当工作图、写 modelRoi、走既有训练链）
bool TemplateExtras::applyStandardShape(const StandardShapeSpec& spec) {
    QString strWhy;   // 20261111 ZJH 不能做的原因
    if (!shapeCapable(&strWhy)) {
        say(strWhy, 2);
        return false;
    }
    const TemplateEntry e = *m_pCtl->current();   // 20261111 ZJH 拷一份条目
    if (!m_pCtl->permitEntry(e)) return false;    // 20261111 ZJH 没权限：先拦下，不换图、不留草稿
    const QString strMismatch = m_pCtl->contextMismatchWhy();   // 20261111 ZJH 评审 I9：工作台工位与这一条对不上：不换图、不留草稿、不训
    if (!strMismatch.isEmpty()) {
        say(strMismatch, 2);
        return false;
    }
    // 20261111 ZJH 画布跟当前图同尺寸（没有图就让 renderStandardShape 按图形自己定）——合成图与实拍图的坐标量级一致，下游 ROI 不必因为换了模型而重画
    int nW = 0, nH = 0;   // 20261111 ZJH 画布宽高
    const HalconCpp::HImage hoNow = m_pCtl->image();   // 20261111 ZJH 眼前这张图
    if (hoNow.IsInitialized()) {   // 20261111 ZJH 有图才取尺寸
        try {
            nW = static_cast<int>(hoNow.Width().L());    // 20261111 ZJH 画布宽
            nH = static_cast<int>(hoNow.Height().L());   // 20261111 ZJH 画布高
        } catch (HalconCpp::HException&) { nW = nH = 0; }   // 20261111 ZJH 取不到就让合成函数自己定
    }
    HalconCpp::HImage hoShape;   // 20261111 ZJH 合成出来的图
    QVariantMap roiShape;        // 20261111 ZJH 合成图上的模型区
    QString strErr;              // 20261111 ZJH 失败原因
    if (!renderStandardShape(spec, nW, nH, &hoShape, &roiShape, &strErr)) {   // 20261111 ZJH 合成标准形状图与模型框
        say(strErr, 3);
        return false;
    }
    const QString strLabel = tr("标准形状：%1 %2 px").arg(standardShapeLabel(spec.strKind)).arg(qRound(spec.dSize));   // 20261111 ZJH 图的说法
    if (!m_pCtl->useGeneratedImage(hoShape, strLabel)) return false;   // 20261111 ZJH 合成图换成眼前的图（失败控制器已说原因）
    clearWarning();                      // 20261111 ZJH S3c：做标准形状：上一次装包的警告作废
    m_pCtl->beginGeneratedDraft(strLabel);   // 20261112 ZJH S3d（评审建议 2）：起一份新草稿（装包带进来的掩模 / 负区域 / 原点在包图坐标系里，不沿用）并记成按合成图做的（眼前的图不是它时训练被拒）
    m_pCtl->onRoiDrawn(roiShape);   // 20261111 ZJH 合成图上的模型框进草稿（与手拖一个框同一条路：已改未训练、一步撤销）
    if (!m_pCtl->train()) return false;   // 20261111 ZJH 开训练（候选 → 回测 → 版本；拒绝时控制器说原因）
    say(tr("标准形状（%1 %2 px）已放到图上，正在训练…").arg(standardShapeLabel(spec.strKind)).arg(qRound(spec.dSize)), 0);   // 20261111 ZJH 训练结果由控制器随后说
    return true;
}

// ---------------------------------------------------------------- 模型区体检

// 20261111 ZJH 体检该不该露：只在框过之后才量（还没框时量的是缺省框，判词与用户即将框的那一块毫无关系，纯属误导——同窗口 refreshModelPage）
bool TemplateExtras::healthShown() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) return false;        // 20261111 ZJH 只有模板类有模型框
    if (!m_pCtl->image().IsInitialized()) return false;               // 20261111 ZJH 没图量不了
    if (m_pCtl->boxMissing()) return false;                           // 20261111 ZJH 还没有能拿去训练的框
    return !m_pCtl->displayRoi().isEmpty();                           // 20261111 ZJH 该画的框空 = 没有
}

// 20261111 ZJH 体检：眼前这张图 + 此刻该画的模型框；按（图换代号 | 条目 | 框的 JSON）缓存（右栏每次重建都问一遍，不能每次都量）。
// 评审 I8：直接量用户实际的框（含转过的 rect2：checkModelRoi 自己按两种存法量），不再折成摆正后的范围
ModelHealth TemplateExtras::health() const {
    if (!healthShown()) return ModelHealth();   // 20261111 ZJH 露不了：bValid 假
    const QVariantMap roiShown = m_pCtl->displayRoi();   // 20261111 ZJH 该画的框（草稿的，否则线上的）
    // 20261111 ZJH 缓存键：图换代号、条目、框的 JSON
    const QString strKey = QStringLiteral("%1|%2|%3").arg(m_pCtl->imageSerial()).arg(m_pCtl->current()->key(), QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(roiShown)).toJson(QJsonDocument::Compact)));
    if (strKey != m_strHealthKey) {   // 20261111 ZJH 换了图 / 条目 / 框：重量
        m_health = checkModelRoi(m_pCtl->image(), roiShown);   // 20261111 ZJH 量框内外反差与边缘占比（大图它自己先缩）
        m_strHealthKey = strKey;                               // 20261111 ZJH 记下
    }
    return m_health;   // 20261111 ZJH 交回
}

// ---------------------------------------------------------------- 自动建议

// 20261111 ZJH 能不能建议：模板类、有模型框键、有图、训练 / 回测不在途
bool TemplateExtras::suggestCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));
    if (pE->eKind != TrainKind::Template || m_pCtl->currentKeys().strRoiKey.isEmpty()) return fail(tr("这一条没有模型框，不能自动建议"));
    if (!m_pCtl->image().IsInitialized()) return fail(tr("先有一张图：换成当前帧 / 调机图，或「从文件打开…」"));   // 20261111 ZJH 没图猜不了
    if (m_pCtl->busy()) return fail(tr("正在训练 / 回测，等它跑完"));
    return true;
}

// 20261111 ZJH 自动建议：猜一个框放进草稿。猜不出来就**只说话、不动画面**（给一个凑合的框比不给更糟：用户会以为软件已替他找对了——同窗口）
bool TemplateExtras::suggestBox() {
    QString strWhy;   // 20261111 ZJH 不能建议的原因
    if (!suggestCapable(&strWhy)) {
        say(strWhy, 2);
        return false;
    }
    const RoiSuggestion sugBox = suggestModelRoi(m_pCtl->image());   // 20261111 ZJH 在眼前这张图上猜（大图它自己先缩、结果放回原图坐标）
    if (!sugBox.bValid) {   // 20261111 ZJH 猜不出来：说原因，不动画面
        say(sugBox.strWhy, 2);
        return false;
    }
    m_pCtl->onRoiDrawn(sugBox.roi);   // 20261111 ZJH 建议框进草稿（同手拖：已改未训练、一步撤销；训练才生效，人来确认——MERLIC easyTouch 的节拍）
    say(tr("已替你摆好模型框（%1）。拖到位后点「训练」建好模型").arg(sugBox.strWhy), 1);   // 20261111 ZJH 说框是哪来的（同窗口：用户得知道图上凭空出现的框是怎么来的）
    return true;
}

// ---------------------------------------------------------------- 金字塔层次

// 20261111 ZJH 按线上模型文件戳刷新逐层轮廓缓存（一次读完全部层再放手，不是每拖一格读一次——理由见 loadModelContoursByLevel）
void TemplateExtras::ensureLevels() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    const QString strStem = (pE && pE->eKind == TrainKind::Template) ? m_pCtl->modelStem() : QString();   // 20261111 ZJH 模型资产主干名（没有 = 空）
    QString strKey;   // 20261111 ZJH 缓存键：主干名 | 模型文件大小 | 修改时刻
    if (!strStem.isEmpty()) {
        const QFileInfo fi(strStem + QStringLiteral(".gshm"));   // 20261111 ZJH 形状模型文件
        strKey = QStringLiteral("%1|%2|%3").arg(strStem).arg(fi.exists() ? fi.size() : -1).arg(fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : 0);
    }
    if (m_bLevelInit && strKey == m_strLevelKey) return;   // 20261111 ZJH 没变：用缓存
    m_bLevelInit = true;      // 20261111 ZJH 缓存有效了（没有模型这个结论也算）
    m_strLevelKey = strKey;   // 20261111 ZJH 记下
    m_vecLevels.clear();      // 20261111 ZJH 旧的作废
    m_strLevelWhy.clear();
    if (strStem.isEmpty()) {   // 20261111 ZJH 没有模型
        m_strLevelWhy = tr("还没有模型：训练通过后才能看金字塔层次");
        return;
    }
    QString strErr;   // 20261111 ZJH 读不出的原因
    m_vecLevels = loadModelContoursByLevel(strStem, &strErr);   // 20261111 ZJH 读逐层轮廓
    if (m_vecLevels.isEmpty()) {   // 20261111 ZJH 读不出：按工具说人话（形状匹配才有 .gshm；训练完模型文件由算子跑过才写）
        // 20261112 ZJH 走查 A：模型文件在、只是摘要里没有重心（老模型）——原因就是 loadModelContoursByLevel 说的那句，别说成「模型文件还没生成」
        const bool bModelFile = QFile::exists(strStem + QStringLiteral(".gshm"));   // 20261112 ZJH 模型文件在不在
        if (pE->strToolType != QLatin1String("ShapeMatch")) m_strLevelWhy = tr("这个工具没有金字塔层次可看（只有形状匹配有）");
        else if (bModelFile && !strErr.isEmpty()) m_strLevelWhy = strErr;   // 20261112 ZJH 模型在、读不出：用读的那一层说的原因（老模型没有重心等）
        else m_strLevelWhy = tr("模型文件还没生成：训练通过后跑一次才有（%1）").arg(strErr);
    }
}

// 20261111 ZJH 线上模型一共几层；不足两层（没有 / 一层）交回 0 并说原因：拖不动的滑块只会让人以为界面卡了（同窗口）
int TemplateExtras::levelCount(QString* pWhy) const {
    ensureLevels();   // 20261111 ZJH 缓存跟上
    if (m_vecLevels.size() >= 2) return static_cast<int>(m_vecLevels.size());   // 20261111 ZJH 层数个位数
    if (pWhy) *pWhy = m_vecLevels.size() == 1 ? tr("模型只有一层，没有层次可看") : m_strLevelWhy;   // 20261111 ZJH 说原因
    return 0;
}

// 20261111 ZJH 第 nLevel 层（1 起）的轮廓：节点名填上（预览条按节点过滤图元，不填就被滤掉）
QVector<abi::OverlayItem> TemplateExtras::levelContours(int nLevel) const {
    ensureLevels();
    if (nLevel < 1 || nLevel > m_vecLevels.size()) return {};   // 20261111 ZJH 越界给空
    QVector<abi::OverlayItem> vecOverlay = m_vecLevels.at(nLevel - 1);   // 20261111 ZJH 这一层
    const QString strNode = m_pCtl->current() ? m_pCtl->current()->strNode : QString();   // 20261111 ZJH 节点名
    for (abi::OverlayItem& itOverlay : vecOverlay) itOverlay.strNode = strNode;        // 20261111 ZJH 逐个填上
    return vecOverlay;
}

// 20261111 ZJH 第 nLevel 层轮廓的点数合计
int TemplateExtras::levelPointCount(int nLevel) const {
    ensureLevels();
    if (nLevel < 1 || nLevel > m_vecLevels.size()) return 0;
    qsizetype nPts = 0;   // 20261111 ZJH 点数合计
    for (const abi::OverlayItem& it : m_vecLevels.at(nLevel - 1)) nPts += it.pts.size();   // 20261111 ZJH 逐条折线累加
    return static_cast<int>(nPts);
}

// 20261111 ZJH S3 修（评审 S3）：放掉垫底的参考图（离开看层 / 收起「更多」区）
void TemplateExtras::releaseLevelBase() {
    m_hoBase = HalconCpp::HImage();   // 20261111 ZJH 句柄放掉（下次看层再读）
    m_strBasePath.clear();
}

// 20261111 ZJH 看层次时垫底的图：线上模型的参考图（窗口里的模板浏览窗也是显示参考图 + 轮廓）；按路径 + 文件戳缓存（20 MP 的图不能每拖一格读一次）
HalconCpp::HImage TemplateExtras::levelBaseImage() const {
    const QString strRel = m_pCtl ? m_pCtl->onlineModel().value(QStringLiteral("refImage")).toString() : QString();   // 20261111 ZJH 线上建模键里的参考图路径
    if (strRel.isEmpty()) return HalconCpp::HImage();   // 20261111 ZJH 没有参考图
    const QString strAbs = absUnderRecipes(m_pCtl->hooks().strRecipesDir, strRel);   // 20261111 ZJH 绝对路径
    const QFileInfo fi(strAbs);   // 20261111 ZJH 文件戳
    const QString strKey = QStringLiteral("%1|%2|%3").arg(strAbs).arg(fi.exists() ? fi.size() : -1).arg(fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : 0);
    if (strKey != m_strBasePath) {   // 20261111 ZJH 换了图 / 文件变了：重读
        m_strBasePath = strKey;
        m_hoBase = HalconCpp::HImage();   // 20261111 ZJH 先清
        if (fi.exists()) {
            try {
                m_hoBase.ReadImage(strAbs.toStdString().c_str());   // 20261111 ZJH 读参考图
            } catch (HalconCpp::HException&) {
                m_hoBase = HalconCpp::HImage();   // 20261111 ZJH 读坏了：当没有
            }
        }
    }
    return m_hoBase;   // 20261111 ZJH 交回（可能未初始化）
}

}   // namespace quartz::ui
