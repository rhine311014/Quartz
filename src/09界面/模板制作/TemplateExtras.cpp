// 20261111 ZJH S3：模板页的「更多」会话（见 TemplateExtras.h 头注）。语义逐项照 NodeSetupWindow 里的宿主逻辑搬：
// onExportTemplate → exportBundle、onImportTemplate → importBundle、onStandardShape → applyStandardShape、
// refreshModelPage 里的体检 → health、onModelSuggest → suggestBox、refreshTemplatePane 里喂金字塔层 → levels。
#include "TemplateExtras.h"
#include "TemplatePageController.h"

#include "ModelBox.h"          // abi::modelBoxOf：模型框两种存法折成轴向范围（体检按四键量）
#include "ModelSuggest.h"      // suggestModelRoi
#include "PathExpand.h"        // abi::expandEnv
#include "Paths.h"             // foundation::Paths::recipes（钩子没给 recipes 目录时的退路）
#include "Solution.h"          // 读 / 写方案
#include "TemplateArtifacts.h" // loadModelContoursByLevel
#include "TemplateBundle.h"    // canExportTemplate / exportTemplate / importTemplate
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
TemplateExtras::TemplateExtras(TemplatePageController* pCtl) : QObject(nullptr), m_pCtl(pCtl) {}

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

// 20261111 ZJH 能不能存：模板类、单份（模板包只存节点级的那一份）、纯逻辑层说能存（有参考图且文件在）
bool TemplateExtras::exportCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));                      // 20261111 ZJH 没选中
    if (pE->eKind != TrainKind::Template) return fail(tr("这一条不是模板类，没有模板包可存"));   // 20261111 ZJH 训练集 / 交付包 / 几何定位没有模板包
    // 20261111 ZJH 多模板里的某一份：模板包只存节点级的那一份（同窗口 canExportTemplate 的说法：暂不支持多模板）
    if (pE->nTemplate >= 0) return fail(tr("多模板里的某一份暂不支持存 / 装模板包（模板包只存节点级的那一份）"));
    QString strWhyNot;   // 20261111 ZJH 纯逻辑层给的原因
    if (!canExportTemplate(m_pCtl->solution(), m_pCtl->registry(), pE->strStation, pE->strNode, &strWhyNot)) return fail(strWhyNot);   // 20261111 ZJH 没建过模 / 参考图不在
    return true;   // 20261111 ZJH 能存
}

// 20261111 ZJH 能不能装：模板类、单份、训练 / 回测不在途（装进来要写参数）
bool TemplateExtras::importCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));
    if (pE->eKind != TrainKind::Template) return fail(tr("这一条不是模板类，没有模板包可装"));
    if (pE->nTemplate >= 0) return fail(tr("多模板里的某一份暂不支持存 / 装模板包（模板包只存节点级的那一份）"));
    if (m_pCtl->busy()) return fail(tr("正在训练 / 回测，等它跑完"));   // 20261111 ZJH 在途的训练回来会盖掉装进来的参数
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
    QDir().mkpath(bundleStartDir());              // 20261111 ZJH 先建好模板根目录，文件框才能落在那里（同窗口）
    const QString strDir = m_pCtl->hooks().fnPickBundleDir(true, bundleStartDir() + QLatin1Char('/') + e.strNode);   // 20261111 ZJH 缺省落在模板根目录下以节点名命名
    if (strDir.isEmpty()) return false;           // 20261111 ZJH 用户取消
    QString strErr;   // 20261111 ZJH 存失败的原因
    if (!exportTemplate(m_pCtl->solution(), m_pCtl->registry(), e.strStation, e.strNode, strDir, &strErr)) {   // 20261111 ZJH 存到所选文件夹
        say(strErr, 3);
        return false;
    }
    say(tr("模板已存到 %1").arg(strDir), 1);   // 20261111 ZJH 说存到了哪里
    return true;
}

// 20261111 ZJH 装模板包：先过权限（没权限不弹文件框）→ 选文件夹 → 经控制器的 applyEdit 一步可撤销地写入
bool TemplateExtras::importBundle() {
    QString strWhy;   // 20261111 ZJH 不能装的原因
    if (!importCapable(&strWhy)) {
        say(strWhy, 2);
        return false;
    }
    const TemplateEntry e = *m_pCtl->current();   // 20261111 ZJH 拷一份条目（权限框 / 文件框开着时清单可能重列）
    if (!m_pCtl->permitEntry(e)) return false;    // 20261111 ZJH 没权限 / 框开着时这一条没了：控制器已说原因
    if (!m_pCtl->hooks().fnPickBundleDir) {
        say(tr("这里没法选文件夹（宿主没接选文件夹框）"), 3);
        return false;
    }
    const QString strDir = m_pCtl->hooks().fnPickBundleDir(false, bundleStartDir());   // 20261111 ZJH 文件框从模板根目录开始
    if (strDir.isEmpty()) return false;   // 20261111 ZJH 用户取消
    QString strErr;   // 20261111 ZJH 装载失败或部分被拒的原因（成功但有被拒的参数时也写在这里）
    // 20261111 ZJH 资产拷进方案 assets、参数逐条经 setParam 落（校验 / 钳位照常生效）；整批登记成一步撤销。已拷进 assets 的文件不回滚（同窗口口径）
    const bool bOk = m_pCtl->applyEdit(
        e, tr("装入模板包到「%1」").arg(m_pCtl->entryTitleOf(e)),
        [&e, &strDir, this](vision::Solution& sol, QString* pErr) { return importTemplate(sol, m_pCtl->registry(), e.strStation, e.strNode, strDir, pErr); },
        &strErr);
    if (!bOk) {   // 20261111 ZJH 装不进去（不像模板包 / 类型对不上 / 参考图指不过去）
        say(strErr, 3);
        return false;
    }
    // 20261111 ZJH 装上了；有几个参数被拒时照实说（同窗口：既然成功，被拒的点名报出来，不静默吞掉）
    say(strErr.isEmpty() ? tr("模板包已装入：参数与参考图已就位。点「训练」可立刻建好模型、留一个版本") : strErr, strErr.isEmpty() ? 1 : 2);
    return true;
}

// ---------------------------------------------------------------- 标准形状

// 20261111 ZJH 能不能做标准形状：模板类、训练 / 回测不在途
bool TemplateExtras::shapeCapable(QString* pWhy) const {
    const auto fail = [pWhy](const QString& strWhy) { if (pWhy) *pWhy = strWhy; return false; };   // 20261111 ZJH 统一的失败出口
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return fail(tr("左边先选一个模板"));
    if (pE->eKind != TrainKind::Template) return fail(tr("这一条不是模板类，不能用标准形状建模"));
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

// 20261111 ZJH 体检：眼前这张图 + 此刻该画的模型框；按（图换代号 | 条目 | 框）缓存（右栏每次重建都问一遍，不能每次都量）
ModelHealth TemplateExtras::health() const {
    if (!healthShown()) return ModelHealth();   // 20261111 ZJH 露不了：bValid 假
    const QVariantMap roiShown = m_pCtl->displayRoi();   // 20261111 ZJH 该画的框（草稿的，否则线上的）
    const abi::ModelBox box = abi::modelBoxOf(roiShown);  // 20261111 ZJH 两种存法折成轴向范围（体检按 r1 / c1 / r2 / c2 四键量）
    const QVariantMap roiBox{{QStringLiteral("r1"), box.dR1}, {QStringLiteral("c1"), box.dC1}, {QStringLiteral("r2"), box.dR2}, {QStringLiteral("c2"), box.dC2}};   // 20261111 ZJH 轴向框
    // 20261111 ZJH 缓存键：图换代号、条目、框的数
    const QString strKey = QStringLiteral("%1|%2|%3").arg(m_pCtl->imageSerial()).arg(m_pCtl->current()->key(), QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(roiBox)).toJson(QJsonDocument::Compact)));
    if (strKey != m_strHealthKey) {   // 20261111 ZJH 换了图 / 条目 / 框：重量
        m_health = checkModelRoi(m_pCtl->image(), roiBox);   // 20261111 ZJH 量框内外反差与边缘占比（大图它自己先缩）
        m_strHealthKey = strKey;                             // 20261111 ZJH 记下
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
    const RoiSuggestion s = suggestModelRoi(m_pCtl->image());   // 20261111 ZJH 在眼前这张图上猜（大图它自己先缩、结果放回原图坐标）
    if (!s.bValid) {   // 20261111 ZJH 猜不出来：说原因，不动画面
        say(s.strWhy, 2);
        return false;
    }
    m_pCtl->onRoiDrawn(s.roi);   // 20261111 ZJH 建议框进草稿（同手拖：已改未训练、一步撤销；训练才生效，人来确认——MERLIC easyTouch 的节拍）
    say(tr("已替你摆好模型框（%1）。拖到位后点「训练」建好模型").arg(s.strWhy), 1);   // 20261111 ZJH 说框是哪来的（同窗口：用户得知道图上凭空出现的框是怎么来的）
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
        m_strLevelWhy = pE->strToolType == QLatin1String("ShapeMatch") ? tr("模型文件还没生成：训练通过后跑一次才有（%1）").arg(strErr)
                                                                        : tr("这个工具没有金字塔层次可看（只有形状匹配有）");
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
    QVector<abi::OverlayItem> vec = m_vecLevels.at(nLevel - 1);   // 20261111 ZJH 这一层
    const QString strNode = m_pCtl->current() ? m_pCtl->current()->strNode : QString();   // 20261111 ZJH 节点名
    for (abi::OverlayItem& it : vec) it.strNode = strNode;        // 20261111 ZJH 逐个填上
    return vec;
}

// 20261111 ZJH 第 nLevel 层轮廓的点数合计
int TemplateExtras::levelPointCount(int nLevel) const {
    ensureLevels();
    if (nLevel < 1 || nLevel > m_vecLevels.size()) return 0;
    qsizetype nPts = 0;   // 20261111 ZJH 点数合计
    for (const abi::OverlayItem& it : m_vecLevels.at(nLevel - 1)) nPts += it.pts.size();   // 20261111 ZJH 逐条折线累加
    return static_cast<int>(nPts);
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
