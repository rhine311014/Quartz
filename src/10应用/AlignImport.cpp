// 20261006 ZJH BetterVision 对位复刻 P1-5b：BV 配置导入的组合根（步骤与「失败什么都不动」的做法见 AlignImport.h 文件头）。
#include "AlignImport.h"
#include "AlignAssembler.h"     // 停引擎、按工位取运行数据重新 load
#include "AlignConfig.h"        // align::AlignConfig：方案 align 段
#include "AlignEngineTypes.h"   // 20261006 ZJH P2-2a 品种的对位方式要哪些辅助点（20261007 ZJH P2-4a 改用按位置的 alignAuxMaskAt / alignAuxMaskText，与装配期同口径）
#include "AlignProduct.h"       // align::AlignProduct：品种的求解方式（2v2 方式 7/8 的告警）
#include "BvConfigImporter.h"   // align::BvConfigImporter：读 BV 目录、落盘运行数据
#include "BvRoughModel.h"       // tools::bv：Model.xml → 模板 → 节点参数（06检测工具/00公共，只用 QtCore）
#include "BvImageTransferModel.h"  // 20261007 ZJH P2-4b tools::bv：位置的取图变换参数（CamDisp → 定位节点的节点级参数；评审 Minor 6：只用 QtCore 的那一半）
#include "ITool.h"              // abi::ITool：造节点做重训校验
#include "Logger.h"             // QZ_LOG*
#include "Paths.h"              // foundation::Paths::recipes：运行数据与资产的缺省根
#include "RecipeDoc.h"          // vision::assetPrefixOf：资产前缀的唯一出处
#include "Solution.h"           // vision::Solution / StationDef / Flow
#include "ToolRegistry.h"       // vision::ToolRegistry：节点类型
#include "TreeNoFollow.h"       // 20261029 ZJH 审核 A6-2：removeTreeNoFollow 挪到 10应用 共用处（StationRename 也用）；20261031 ZJH 审核 P3e：再下沉到 00工程底座（foundation::）
#include <QCoreApplication>     // QCoreApplication::translate：报错在产生处翻译
#include <QCryptographicHash>   // 模板文件内容比对（MD5）
#include <QDir>                 // 建目录、删旁路
#include <QFile>                // 拷贝 / 改名 / 删除
#include <QFileInfo>            // 路径拆分
#include <QJsonArray>           // comm 段通道表
#include <QJsonObject>          // 各段 JSON
#include <QMap>                 // 20261006 ZJH P1-7 品种 → 模板集
#include <QRegularExpression>   // DeviceID「型号(序列号)」
#include <QSet>                 // 名字集合
#include <QUuid>                // 旁路目录的随机后缀
#include <QHash>                // 20261007 ZJH P2-4b 位置号 → 取图变换
#include <algorithm>            // std::sort / std::clamp
#include <array>                // 20261007 ZJH P2-4b 评审 M2：预处理五项原值
#include <cmath>                // 20261007 ZJH P2-4b std::fabs（比 γ）
#include <memory>               // unique_ptr
#include <utility>              // 20261007 ZJH P2-4a 评审 M1 std::pair：定位节点带上它是哪一侧
#include <vector>               // 资产搬运记录

namespace quartz::app {

namespace {

namespace bv = quartz::tools::bv;                     // 20261006 ZJH BV 粗定位模板模型（20261007 ZJH P2-4a 起含 102 / 103 / 104 / 105 / 302 的精定位段）
constexpr const char* kLogTag = "AlignImport";        // 20261006 ZJH 日志模块名
constexpr const char* kBvRoughType = "BvRoughLocate";  // 20261006 ZJH BV 粗定位节点类型名（插件 staticTypeName，定了不改）
constexpr const char* kImageSourceType = "ImageSource";   // 20261006 ZJH 图像源节点类型名
// 20261006 ZJH 画布上的摆放（像素）：图像源在左、几个定位节点在右竖排
constexpr double kNodeLeftX = 60.0;     // 20261006 ZJH 图像源 x
constexpr double kNodeRightX = 360.0;   // 20261006 ZJH 定位节点 x
constexpr double kNodeTopY = 60.0;      // 20261006 ZJH 第一行 y
constexpr double kNodeRowDy = 140.0;    // 20261006 ZJH 行距

// 20261006 ZJH 一类 Mark 的内部标识（写回位置映射时按它分；P1-7 起不再进品种登记——D-084 的登记已撤销）
constexpr const char* kTplKindTarget = "target";   // 20261006 ZJH 目标 Mark
constexpr const char* kTplKindObject = "object";   // 20261006 ZJH 对象 Mark
constexpr const char* kTplKindCalib = "calib";     // 20261006 ZJH 标定 Mark
constexpr const char* kTplKindVirtual = "virtualObject";   // 20261006 ZJH P2-3 虚拟对象 Mark

// 20261006 ZJH 一类 Mark：BV 模板类名 ↔ 内部标识 ↔ 生成的节点名
struct MarkKind {
    const char* szBvKind;    // 20261006 ZJH BvTemplateRef::strKind（Target / Object / Calib）
    const char* szTplKind;   // 20261006 ZJH kTplKind*（写回位置映射时按它分）
    const char* szNode;      // 20261006 ZJH 生成的节点名
};
// 20261006 ZJH 装进位置工位的四类：P1 的目标 / 对象 / 标定，P2-3 加虚拟对象（BV VirtualObjectModels/Pos<k>_M0，只有模板 0）；关联 / 检测模板仍不装
const MarkKind kMarkKinds[] = {
    {"Target", kTplKindTarget, kAlignImportTargetNode},  // 20261031 ZJH 目标 Mark：BV 类名、内部标识、节点名
    {"Object", kTplKindObject, kAlignImportObjectNode},
    {"Calib", kTplKindCalib, kAlignImportCalibNode},
    {"VirtualObject", kTplKindVirtual, kAlignImportVirtualObjectNode},
};

// 20261006 ZJH P1-7 一个品种在一个位置、一类 Mark 上的模板集（模板 0 + 候补 1..4；没有的槽 vecPresent 为假）
struct KindSet {
    QVector<bv::BvRoughTemplate> vecTpl = QVector<bv::BvRoughTemplate>(bv::kBvCandidateCount);   // 20261006 ZJH 五个槽的模板
    QVector<bool> vecPresent = QVector<bool>(bv::kBvCandidateCount, false);                     // 20261006 ZJH 五个槽有没有
};

// 20261006 ZJH 一个模板读出来、校过之后的样子
struct TplLoaded {
    align::BvTemplateRef ref;      // 20261006 ZJH 导入器的记录（工位、品种、类、位置、候补、相对路径）
    bool bUsable = false;          // 20261006 ZJH 能装进节点（读得出、节点复刻的工具类型、节点收参数）
    QString strWhy;                // 20261006 ZJH 不可用 / 重训失败的原因
    bv::BvRoughTemplate tpl;       // 20261006 ZJH 模板（strRefImage 先是 BV 原图的绝对路径，装节点时换成资产相对路径）
    QString strAssetRel;           // 20261006 ZJH 资产相对路径（相对 recipes：<资产前缀>/<工位>/<节点>_M<j>.ref.bmp）
};

// 20261006 ZJH 一次资产搬运（旁路 → 正式）。评审 m8：资产按内容命名（名字里带 Model.bmp 的 MD5 前 12 位），**从不覆盖**已有文件——
// 正式位置已有同名文件且内容相同 = 直接用（bReuse，不搬、回滚也不碰）；内容不同 = 导入失败。于是导入崩在任何一步，
// 盘上那份方案（旧的或新的）引用的资产都还在、内容都对，不需要备份与「下次回滚」
struct AssetMove {
    QString strStaged;      // 20261006 ZJH 旁路里的文件
    QString strFinal;       // 20261006 ZJH 正式位置
    QByteArray baDigest;    // 20261006 ZJH 内容摘要（MD5，名字里那 12 位的全长）
    bool bReuse = false;    // 20261006 ZJH 正式位置已有内容相同的文件：不搬
    bool bMoved = false;    // 20261006 ZJH 已改名到正式位置（回滚时删的只有这些）
};

// 20261006 ZJH 旁路目录守卫：函数无论从哪条路返回都删掉旁路（不跟随链接：目录是本函数刚建的）
struct DirGuard {
    QString strDir;   // 20261006 ZJH 目录（空 = 不删）
    // 20261031 ZJH 析构时删掉旁路目录
    ~DirGuard() {
        // 20261006 ZJH 有才删
        if (!strDir.isEmpty()) {
            QDir(strDir).removeRecursively();  // 20261031 ZJH 删整棵旁路（目录是本函数刚建的）
        }
    }
};

// 20261006 ZJH 评审 m12：本次导入 mkpath 建出来的目录。守卫在函数返回时逐个 rmdir（最深的先删）——rmdir 只删空目录：
// 失败回滚之后这些目录是空的，删掉（导入前没有的目录不留）；成功时装着资产的目录删不掉，原样留着。
// **声明在 DirGuard 之前**：逆序析构时旁路先被删，它的上级空目录才删得掉
struct CreatedDirsGuard {
    QStringList lstDirs;   // 20261006 ZJH 建出来的目录（绝对路径）
    // 20261031 ZJH 析构时逐个删本次建出来的空目录
    ~CreatedDirsGuard() {
        QStringList lst = lstDirs;   // 20261006 ZJH 拷一份排序
        // 20261006 ZJH 路径长的（更深的）先删
        std::sort(lst.begin(), lst.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
        for (const QString& strDir : lst) {  // 20261031 ZJH 逐个目录，从深到浅
            QDir().rmdir(strDir);   // 20261006 ZJH 非空 / 已不在都失败，不管
        }
    }
};

// 20261006 ZJH 评审 m12：mkpath 并把这一次新建的各级目录记进 *pCreated（导入前已在的不记）。失败返回假
bool mkpathTracked(const QString& strDir, QStringList* pCreated) {
    QStringList lstMissing;                                                   // 20261006 ZJH 还不存在的各级（浅 → 深）
    QString strCur = QDir::cleanPath(QFileInfo(strDir).absoluteFilePath());   // 20261006 ZJH 从目标往上找
    // 20261006 ZJH 一路往上，直到碰到已存在的一级（或到根）
    while (!strCur.isEmpty() && !QFileInfo::exists(strCur)) {
        lstMissing.prepend(strCur);                                           // 20261006 ZJH 这一级要新建
        const QString strParent = QFileInfo(strCur).absolutePath();           // 20261006 ZJH 上一级
        // 20261006 ZJH 到根了（上一级就是自己）：停
        if (strParent == strCur) {
            break;
        }
        strCur = strParent;                                                   // 20261006 ZJH 往上
    }
    // 20261006 ZJH 建不出来：交回假（已建的部分仍记下，守卫照样收）
    const bool bOk = QDir().mkpath(strDir);
    // 20261031 ZJH 逐个本次缺的目录核一遍
    for (const QString& s : lstMissing) {
        // 20261006 ZJH 真建出来了才记（mkpath 半途失败时后面几级不在）
        if (QFileInfo::exists(s) && !pCreated->contains(s)) {
            pCreated->append(s);  // 20261031 ZJH 记下本次新建的这一级
        }
    }
    return bOk;   // 20261006 ZJH 返回
}

// 20261029 ZJH 审核 A6-2：removeTreeNoFollow（删目录树不钻链接 / 联接点）原样挪到 TreeNoFollow.h/.cpp，StationRename 收回源也用它
// 20261031 ZJH 审核 P3e：TreeNoFollow.h/.cpp 又下沉到 00工程底座（09界面 也要用），命名空间改成 quartz::foundation

// 20261006 ZJH 文件内容摘要（MD5；读不了给空）。同一个文件只算一次（资产命名与 P1-7 的读模板缓存键反复用到）
QByteArray fileDigest(const QString& strPath, QHash<QString, QByteArray>* pCache) {
    const auto it = pCache->constFind(strPath);   // 20261006 ZJH 算过没有
    if (it != pCache->constEnd()) {               // 20261031 ZJH 算过就直接用
        return it.value();   // 20261006 ZJH 用缓存
    }
    QByteArray baDigest;   // 20261006 ZJH 结果
    QFile f(strPath);      // 20261006 ZJH 文件
    // 20261006 ZJH 读得开才算（读不了 = 空摘要，与「没有这个文件」同等对待）
    if (f.open(QIODevice::ReadOnly)) {
        QCryptographicHash h(QCryptographicHash::Md5);   // 20261006 ZJH 只比相等，MD5 足够
        h.addData(&f);                                   // 20261006 ZJH 流式读，不整份进内存
        baDigest = h.result();                           // 20261006 ZJH 摘要
    }
    pCache->insert(strPath, baDigest);   // 20261006 ZJH 记缓存
    return baDigest;                     // 20261006 ZJH 返回
}

// 20261006 ZJH 读一个模板并在一个新造的 BV 粗定位节点上校验（见文件头 ②）：
//   ① bv::loadModelDir（缺键、节点不复刻的工具类型、掩模模板、缺 Model.bmp → 不可用）；
//   ② 训练图置空交节点 applyParams（只校参数、不训练；节点拒收 = 不可用）；
//   ③ 训练图换成 BV 原图、训练计数 +1 再 applyParams（强制训一遍；失败 = 照装、记警告）。
// pNotes 收 loadModelDir 的「照导但要告知」事项
TplLoaded loadTemplate(const align::BvTemplateRef& ref, const QString& strRoot, const vision::ToolRegistry& registry, QStringList* pNotes,
                       bool* pbTrainFailed) {
    TplLoaded t;                // 20261006 ZJH 结果
    t.ref = ref;                // 20261006 ZJH 记录
    *pbTrainFailed = false;     // 20261006 ZJH 缺省没失败
    // 20261006 ZJH 导入器已读出工具类型且节点不复刻它：不必再读（20261007 ZJH P2-4a 起 101 之外还收 102 / 103 / 104 / 105 / 302 卡尺精定位；
    // 301 组合粗定位、106、201 / 202、401、501 / 502 属 P3 以后）
    if (ref.nToolType >= 0 && !bv::isSupportedToolType(ref.nToolType)) {
        t.strWhy = QCoreApplication::translate("quartz::app::AlignImport", "工具类型 %1：BV 粗定位节点复刻 101 / 102 / 103 / 104 / 105 / 302，这一种属 P3 以后，不导入").arg(ref.nToolType);   // 20261007 ZJH 原因
        return t;   // 20261006 ZJH 不可用
    }
    const QString strDir = QFileInfo(strRoot + QLatin1Char('/') + ref.strModelXml).absolutePath();   // 20261006 ZJH 模板目录
    bv::BvModelXmlInfo info;   // 20261006 ZJH 附带信息（不用）
    QString strErr;            // 20261006 ZJH 原因
    // 20261006 ZJH ① 读 Model.xml + Model.bmp
    if (!bv::loadModelDir(strDir, &t.tpl, &info, pNotes, &strErr)) {
        t.strWhy = strErr;   // 20261006 ZJH 原因（已点名文件与键）
        return t;            // 20261006 ZJH 不可用
    }
    std::unique_ptr<abi::ITool> pCheck = registry.create(QLatin1String(kBvRoughType));   // 20261006 ZJH 校参数用的节点
    // 20261006 ZJH 防御：调用方已查过类型在
    if (!pCheck) {
        // 20261031 ZJH 交出原因：没有 BV 粗定位插件
        t.strWhy = QCoreApplication::translate("quartz::app::AlignImport", "没有加载 BV 粗定位插件");
        return t;   // 20261006 ZJH 不可用
    }
    bv::BvRoughTemplate tplNoImage = t.tpl;   // 20261006 ZJH ② 训练图置空：applyParams 只校参数
    tplNoImage.strRefImage.clear();           // 20261031 ZJH 去掉训练图路径
    abi::ParamSet psCheck;   // 20261006 ZJH 节点参数
    const QVariantMap mCheck = bv::templatesToNodeParams({tplNoImage}, {true});   // 20261006 ZJH 只有模板 0
    for (auto it = mCheck.cbegin(); it != mCheck.cend(); ++it) {                  // 20261031 ZJH 逐键灌进参数集
        psCheck.set(it.key(), it.value());   // 20261006 ZJH 逐键
    }
    // 20261006 ZJH 节点拒收（跨键：训练框太小、角度上下限颠倒…）：装不进去
    if (!pCheck->applyParams(psCheck, &strErr)) {
        // 20261031 ZJH 交出节点拒收的原因
        t.strWhy = QCoreApplication::translate("quartz::app::AlignImport", "BV 粗定位节点拒收这份模板：%1").arg(strErr);
        return t;   // 20261006 ZJH 不可用
    }
    t.bUsable = true;   // 20261006 ZJH 能装
    // 20261006 ZJH ③ 用 BV 原图强制训一遍（训练计数 0 → 1 = 点了「训练」，训不成 applyParams 返回假并说明）
    abi::ParamSet psTrain;   // 20261006 ZJH 训练用参数
    const QVariantMap mTrain = bv::templatesToNodeParams({t.tpl}, {true});   // 20261006 ZJH 训练图 = BV 原图
    for (auto it = mTrain.cbegin(); it != mTrain.cend(); ++it) {             // 20261031 ZJH 逐键灌进参数集
        psTrain.set(it.key(), it.value());   // 20261006 ZJH 逐键
    }
    psTrain.set(QStringLiteral("trainRequest"), 1);   // 20261006 ZJH 强制重训
    // 20261006 ZJH 训不成：照装（节点运行时按未训练报 −12，用户在画布上换图重训），记警告
    if (!pCheck->applyParams(psTrain, &strErr)) {
        *pbTrainFailed = true;                       // 20261006 ZJH 告诉调用方
        t.strWhy = QCoreApplication::translate("quartz::app::AlignImport", "重训失败：%1").arg(strErr);   // 20261006 ZJH 原因
    }
    return t;   // 20261006 ZJH 交回
}

// 20261006 ZJH DeviceID「型号(序列号)」拆开；没有括号时整串当序列号。返回假 = 空串
bool parseDeviceId(const QString& strDeviceId, QString* pModel, QString* pSerial) {
    static const QRegularExpression s_re(QStringLiteral(R"re(^\s*(.*?)\s*\(([^()]+)\)\s*$)re"));   // 20261006 ZJH 型号(序列号)
    const QString s = strDeviceId.trimmed();   // 20261006 ZJH 去空白
    // 20261006 ZJH 空：没有
    if (s.isEmpty()) {
        return false;  // 20261031 ZJH 空串拆不出
    }
    const QRegularExpressionMatch m = s_re.match(s);   // 20261006 ZJH 匹配
    // 20261006 ZJH 有括号：拆开
    if (m.hasMatch()) {
        *pModel = m.captured(1).trimmed();    // 20261006 ZJH 型号
        *pSerial = m.captured(2).trimmed();   // 20261006 ZJH 序列号
        return !pSerial->isEmpty();           // 20261006 ZJH 序列号不能空
    }
    pModel->clear();   // 20261006 ZJH 没有型号
    *pSerial = s;      // 20261006 ZJH 整串当序列号
    return true;       // 20261006 ZJH 拆到了
}

// 20261006 ZJH 一个 BV 工位第 i 台相机的 CamParam 段（导入器原样存在 ws.extra["bvWorkStation"]["CamParam"]["CamParam<i>"]）
QJsonObject camParamOf(const align::AlignWorkstationConfig& ws, int nCam) {
    const QJsonObject oWs = ws.extra.value(QStringLiteral("bvWorkStation")).toObject();    // 20261006 ZJH 工位其余段
    const QJsonObject oCams = oWs.value(QStringLiteral("CamParam")).toObject();            // 20261006 ZJH 相机段
    return oCams.value(QStringLiteral("CamParam%1").arg(nCam)).toObject();                 // 20261006 ZJH 这一台
}

// 20261006 ZJH 名字里只留字母数字与 _ -（序列号进相机名）
QString safeName(const QString& s) {
    QString out;   // 20261006 ZJH 结果
    for (const QChar c : s) {  // 20261031 ZJH 逐个字符过滤
        out += (c.isLetterOrNumber() && c.unicode() < 128) || c == QLatin1Char('_') || c == QLatin1Char('-') ? c : QLatin1Char('_');   // 20261006 ZJH 其余换下划线
    }
    return out;   // 20261006 ZJH 返回
}

// 20261006 ZJH 方案 comm 段里的通道名
QSet<QString> channelNamesOf(const QJsonObject& comm) {
    QSet<QString> set;   // 20261006 ZJH 结果
    for (const QJsonValue& v : comm.value(QStringLiteral("channels")).toArray()) {  // 20261031 ZJH 逐条通道
        set.insert(v.toObject().value(QStringLiteral("name")).toString());   // 20261006 ZJH 名字
    }
    return set;   // 20261006 ZJH 返回
}

// 20261006 ZJH 资产搬运回滚：本次放到正式位置的新文件删掉（逆序；复用的、原来就在的不碰——资产从不覆盖，没有要改回的旧文件）。
// 删空了的目录由 CreatedDirsGuard 收。删不掉的写进 *pWarn
void rollbackAssets(std::vector<AssetMove>* pMoves, QStringList* pWarn) {
    // 20261031 ZJH 逐条搬运记录倒着回滚
    for (auto it = pMoves->rbegin(); it != pMoves->rend(); ++it) {
        // 20261006 ZJH 新文件已经放上去：删掉
        if (it->bMoved) {
            // 20261006 ZJH 删不掉（被占用）：说一声（留下的只是一个没人引用的文件，名字带摘要，不会被误用）
            if (!QFile::remove(it->strFinal)) {
                // 20261031 ZJH 删不掉：点名留下的新资产
                *pWarn << QCoreApplication::translate("quartz::app::AlignImport", "回滚时删不掉新资产 %1").arg(QDir::toNativeSeparators(it->strFinal));
            }
            it->bMoved = false;   // 20261006 ZJH 回滚过了
        }
    }
}


// 20261007 ZJH P2-4b 一个位置的取图变换（BV CamDisp<k> 的生效值；Gamma 与预处理原值一并记下，算「共用相机的位置实际用谁的变换」用）
struct PosTransfer {
    bv::BvImageTransfer t;   // 20261007 ZJH 旋转 / 镜像 / 预处理（Bayer 配置里没有：BV 按相机像素格式定，导入一律「不解」）
    bool bGammaOn = false;   // 20261007 ZJH GammaCorrectionEnable 非 0
    double dGamma = 1.0;     // 20261007 ZJH Gamma 原值（读不出按 1；BV 比 |Δγ| 用）
    double dNodeGamma = 1.0;  // 20261007 ZJH P2-4b 评审 M2：写进节点参数 gamma 的值（关 = 1；开着而越出 [0, 10] 按 1 并已告警）
    // 20261007 ZJH P2-4b 评审 M2：预处理五项原值（UsePreProcessParam / MorphType / MorphStructType / CustomCoreWidth / CustomCoreHeight）——
    // BV ImgPreProcessParam::operator!=（vsVisionAlignDef.h:665-674）逐项比原值，没开预处理时处理方式不同也算不同
    std::array<int, 5> arrPreRaw{0, 0, 0, 1, 1};
};

// 20261007 ZJH P2-4b 读 CamDisp 里一个整数键（BV GetElemData(int&)）：缺了取 nDefault（BV ImageRoi / ImgPreProcessParam 的结构缺省；
// 「段在而键缺」的沿用值导入器已补进 bvCamDisp）；不是整数 → 失败并点名（导入器的口径：值格式不对就拒，BV 的 _ttoi 会把 "abc" 读成 0）
bool camDispInt(const QJsonObject& oDisp, const char* szKey, int nDefault, int nPos, int* pnOut, QString* pErr) {
    const QJsonValue v = oDisp.value(QLatin1String(szKey));   // 20261007 ZJH 原文（导入器存的是叶子文本）
    // 20261007 ZJH 缺键：结构缺省
    if (v.isUndefined() || v.isNull()) {
        *pnOut = nDefault;                                     // 20261007 ZJH 缺省
        return true;                                           // 20261007 ZJH 成功
    }
    bool bOk = false;                                          // 20261007 ZJH 解析成功没有
    const int n = v.toString().trimmed().toInt(&bOk);          // 20261007 ZJH 原文转整数
    // 20261007 ZJH 不是整数：拒绝导入
    if (!bOk) {
        // 20261031 ZJH 点名位置、键与原文
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的 CamDisp %2「%3」不是整数").arg(nPos + 1).arg(QLatin1String(szKey)).arg(v.toString());
        return false;                                          // 20261007 ZJH 失败
    }
    *pnOut = n;                                                // 20261007 ZJH 写出
    return true;                                               // 20261007 ZJH 成功
}

// 20261007 ZJH P2-4b 一个位置的 CamDisp → 取图变换（规则照 BV，差异登记表 R-118）：
//   · R：0..3 → 0° / 90° / 180° / 270°，其它值按 0°（BV switch default）并告警；MH / MV 非 0 即开（BOOL），组合成 4 种镜像；
//   · UsePreProcessParam 非 0 即开；MorphType 不在 0..7 而预处理开着：BV 的 switch 没有这一支 = 什么都不做 → 按关并告警；
//   · MorphStructType：0..6 原样，≥7 按横线（BV ≥6 退横线，与 6 = 自定义只对腐蚀 / 膨胀同一条规则）；负数而真要用到结构元时 BV 把非法枚举传进闭源库
//     （未定义）→ 按横线并告警；
//   · 自定义核真要用到（预处理开、结构元 6、腐蚀 / 膨胀）时宽高必须在 [1, 999]，否则拒绝导入（BV 建 W×H 掩模，≤0 无定义）；用不到时原值钳进范围照带着。
// 失败返回假并写原因；告警追加进 *pWarn
bool camDispTransferOf(const QJsonObject& oDisp, int nPos, PosTransfer* pOut, QStringList* pWarn, QString* pErr) {
    int nMh = 0, nMv = 0, nR = 0, nUse = 0, nType = 0, nStruct = 0, nCoreW = 1, nCoreH = 1, nGammaOn = 0;   // 20261007 ZJH 原值（BV 结构缺省）
    if (!camDispInt(oDisp, "MH", 0, nPos, &nMh, pErr)) return false;                        // 20261007 ZJH 水平镜像
    if (!camDispInt(oDisp, "MV", 0, nPos, &nMv, pErr)) return false;                        // 20261007 ZJH 垂直镜像
    if (!camDispInt(oDisp, "R", 0, nPos, &nR, pErr)) return false;                          // 20261007 ZJH 旋转码
    if (!camDispInt(oDisp, "UsePreProcessParam", 0, nPos, &nUse, pErr)) return false;       // 20261007 ZJH 预处理开关
    if (!camDispInt(oDisp, "MorphType", 0, nPos, &nType, pErr)) return false;               // 20261007 ZJH 形态学类型
    if (!camDispInt(oDisp, "MorphStructType", 0, nPos, &nStruct, pErr)) return false;       // 20261007 ZJH 结构元
    if (!camDispInt(oDisp, "CustomCoreWidth", 1, nPos, &nCoreW, pErr)) return false;        // 20261007 ZJH 自定义核宽
    if (!camDispInt(oDisp, "CustomCoreHeight", 1, nPos, &nCoreH, pErr)) return false;       // 20261007 ZJH 自定义核高
    if (!camDispInt(oDisp, "GammaCorrectionEnable", 0, nPos, &nGammaOn, pErr)) return false;   // 20261007 ZJH Gamma 开关
    PosTransfer pt;                                                                          // 20261007 ZJH 输出
    pt.t.rotation = bv::rotationFromBv(nR);                                                  // 20261007 ZJH 0..3 原样、其它按 0°
    // 20261007 ZJH R 越界：BV 按 0°，照抄并提示（多半是手改坏的配置）
    if (nR < 0 || nR > 3) {
        // 20261031 ZJH 告警：点名位置与越界的旋转码
        pWarn->append(QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的 CamDisp R「%2」不是 0..3：照 BV 按 0°（不旋转）").arg(nPos + 1).arg(nR));
    }
    pt.t.mirror = bv::mirrorFromBv(nMh != 0, nMv != 0);                                      // 20261007 ZJH 两个布尔组合
    pt.t.bPreProcess = nUse != 0;                                                            // 20261007 ZJH 预处理开关
    // 20261007 ZJH 形态学类型：0..7 原样
    if (nType >= 0 && nType <= 7) {
        pt.t.morphType = static_cast<bv::BvMorphType>(nType);  // 20261031 ZJH 原样转成形态学类型
    } else if (pt.t.bPreProcess) {  // 20261031 ZJH 不在 0..7 而预处理开着
        // 20261007 ZJH 开着却不是 0..7：BV 什么都不做——按关，提示
        pt.t.bPreProcess = false;
        // 20261031 ZJH 告警：点名位置与非法的形态学类型
        pWarn->append(QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的 CamDisp MorphType「%2」不是 0..7：BV 不做任何预处理，按关导入").arg(nPos + 1).arg(nType));
    }
    const bool bErodeDilate = pt.t.morphType == bv::BvMorphType::Erode || pt.t.morphType == bv::BvMorphType::Dilate;   // 20261007 ZJH 自定义核能生效的两种
    const bool bUsesStruct = pt.t.bPreProcess && pt.t.morphType != bv::BvMorphType::Median;   // 20261007 ZJH 结构元真会被用到
    // 20261007 ZJH 结构元：0..6 原样，≥7 横线（与 BV 等价），负数横线（用到时提示：BV 未定义）
    if (nStruct >= 0 && nStruct <= 6) {
        pt.t.morphStruct = static_cast<bv::BvMorphStruct>(nStruct);  // 20261031 ZJH 原样转成结构元
    } else {  // 20261031 ZJH 越界：一律按横线
        pt.t.morphStruct = bv::BvMorphStruct::HLine;                 // 20261031 ZJH 1×3 横线
        if (nStruct < 0 && bUsesStruct) {  // 20261031 ZJH 负数且真会用到结构元
            // 20261031 ZJH 告警：点名位置与负数结构元
            pWarn->append(QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的 CamDisp MorphStructType「%2」是负数：BV 把非法结构元传进闭源库（行为未定义），按 1×3 横线导入").arg(nPos + 1).arg(nStruct));
        }
    }
    // 20261007 ZJH 自定义核真会被用到：宽高必须在 [1, 999]
    const bool bCustomUsed = bUsesStruct && pt.t.morphStruct == bv::BvMorphStruct::Custom && bErodeDilate;
    // 20261031 ZJH 自定义核的宽与高逐个核范围
    for (const auto& kv : {std::pair<const char*, int>{"CustomCoreWidth", nCoreW}, std::pair<const char*, int>{"CustomCoreHeight", nCoreH}}) {
        if (bCustomUsed && (kv.second < bv::kBvCoreSizeMin || kv.second > bv::kBvCoreSizeMax)) {  // 20261031 ZJH 真会用到而超出范围
            // 20261031 ZJH 点名位置、键、原值与合法范围
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的 CamDisp %2「%3」超出 [%4, %5]（自定义核开着：预处理 + 腐蚀 / 膨胀 + 结构元 6）")
                                  .arg(nPos + 1).arg(QLatin1String(kv.first)).arg(kv.second).arg(bv::kBvCoreSizeMin).arg(bv::kBvCoreSizeMax);
            return false;                                                                    // 20261007 ZJH 拒绝导入
        }
    }
    pt.t.nCoreWidth = std::clamp(nCoreW, bv::kBvCoreSizeMin, bv::kBvCoreSizeMax);            // 20261007 ZJH 用不到时钳进范围（原值照样在 bvCamDisp 里）
    pt.t.nCoreHeight = std::clamp(nCoreH, bv::kBvCoreSizeMin, bv::kBvCoreSizeMax);           // 20261007 ZJH 同上
    pt.arrPreRaw = {nUse, nType, nStruct, nCoreW, nCoreH};                                   // 20261007 ZJH 评审 M2：预处理原值（BV 判「预处理相同」逐项比它）
    pt.bGammaOn = nGammaOn != 0;                                                             // 20261007 ZJH Gamma 开关（BV BOOL：非 0 即开）
    bool bNum = false;                                                                       // 20261007 ZJH γ 能不能读
    const QString strGamma = oDisp.value(QStringLiteral("Gamma")).toString();               // 20261007 ZJH γ 原文
    const double dGamma = strGamma.trimmed().toDouble(&bNum);                                // 20261007 ZJH γ 原值
    pt.dGamma = bNum ? dGamma : 1.0;                                                         // 20261007 ZJH 读不出按 1（比较用）
    // 20261006 ZJH 位置的软件 Gamma：BV CamDisp<k>（GammaCorrectionEnable / Gamma）= 位置工位自己的设置（引擎按模板切 Gamma 时临时盖掉）。
    // 20261007 ZJH 评审 M2：从建节点处挪到这里（每个位置各算一次、各告一次；节点用的是有效变换那个位置的值）
    if (pt.bGammaOn) {
        const bool bInRange = bNum && dGamma >= 0.0 && dGamma <= 10.0;                       // 20261006 ZJH 节点规格 [0,10]
        pt.dNodeGamma = bInRange ? dGamma : 1.0;                                             // 20261006 ZJH 越界按不变换
        // 20261006 ZJH 值不合法：说一声
        if (!bInRange) {
            // 20261031 ZJH 告警：点名位置与越界的 Gamma
            pWarn->append(QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的软件 Gamma「%2」不在 [0,10]，按 1（不变换）").arg(nPos + 1).arg(strGamma));
        }
    }
    *pOut = pt;                                                                              // 20261007 ZJH 交出
    return true;                                                                             // 20261007 ZJH 成功
}

// 20261007 ZJH P2-4b 评审 M2：BV vcBaseVisionAlign::IsCamTransferSame（B:35600-35640）的判定——20261007 ZJH P2-5b 起抽成 alignCamTransferSame
//（AlignImport.h，纯函数，与 alignTransferSources 一起有用例）。**不比旋转 / 镜像**（D-183）

// 20261007 ZJH P2-4b 评审 M2：一个位置的取图变换写成人看的一句（告警点名用）：「旋转 90° / 镜像 水平 / 预处理 close·diamond / Gamma 0.9」
QString describeTransfer(const PosTransfer& pt) {
    // 20261031 ZJH 镜像名表，下标就是镜像枚举值
    static const char* const s_aszMirror[] = {QT_TRANSLATE_NOOP("quartz::app::AlignImport", "无"), QT_TRANSLATE_NOOP("quartz::app::AlignImport", "水平"),
                                              QT_TRANSLATE_NOOP("quartz::app::AlignImport", "垂直"), QT_TRANSLATE_NOOP("quartz::app::AlignImport", "水平 + 垂直")};   // 20261007 ZJH 镜像名（下标 = 枚举值）
    const QString strRot = bv::rotationParamValues().at(static_cast<int>(pt.t.rotation));                                 // 20261007 ZJH 旋转度数
    const QString strMirror = QCoreApplication::translate("quartz::app::AlignImport", s_aszMirror[static_cast<int>(pt.t.mirror)]);   // 20261007 ZJH 镜像
    QString strPre = QCoreApplication::translate("quartz::app::AlignImport", "关");                                      // 20261007 ZJH 预处理：缺省关
    // 20261007 ZJH 开着：处理方式·结构元（自定义核带宽高）
    if (pt.t.bPreProcess) {
        // 20261031 ZJH 处理方式与结构元的名字拼起来
        strPre = bv::morphTypeParamValues().at(static_cast<int>(pt.t.morphType)) + QStringLiteral("·")
                 + bv::morphStructParamValues().at(static_cast<int>(pt.t.morphStruct));                                 // 20261007 ZJH 处理方式·结构元
        if (pt.t.morphStruct == bv::BvMorphStruct::Custom) strPre += QStringLiteral(" %1×%2").arg(pt.t.nCoreWidth).arg(pt.t.nCoreHeight);   // 20261007 ZJH 自定义核宽高
    }
    const QString strGamma = pt.bGammaOn ? QStringLiteral("Gamma %1").arg(pt.dGamma)                                  // 20261007 ZJH 开着：Gamma 值
                                         : QCoreApplication::translate("quartz::app::AlignImport", "Gamma 关");      // 20261007 ZJH 关着
    return QCoreApplication::translate("quartz::app::AlignImport", "旋转 %1° / 镜像 %2 / 预处理 %3 / %4").arg(strRot, strMirror, strPre, strGamma);   // 20261007 ZJH 交回
}

// 20261007 ZJH P2-4b 评审 M2：两个位置写进节点的东西是否相同（节点级变换参数 + 节点 gamma）——相同时「沿用谁的」不影响节点，不必告警
bool sameNodeTransfer(const PosTransfer& a, const PosTransfer& b) {
    return bv::transferToParams(a.t) == bv::transferToParams(b.t) && a.dNodeGamma == b.dNodeGamma;   // 20261007 ZJH 逐键相同
}

}  // namespace

// 20261031 ZJH 导入时给一个 BV 相机起的映射键：工位名加相机号
QString alignImportCameraKey(const QString& strWorkstation, int nCamIndex) {
    return strWorkstation + QLatin1Char('#') + QString::number(nCamIndex);   // 20261006 ZJH "WS0#0"
}

// 20261031 ZJH 两个位置的取图变换在 BV 口径下是否相同：比预处理原值与 Gamma，不比旋转镜像
bool alignCamTransferSame(const AlignPosTransferKey& a, const AlignPosTransferKey& b) {
    if (a.arrPreRaw != b.arrPreRaw) return false;                          // 20261007 ZJH 预处理原值有一项不同（ImgPreProcessParam::operator!=）
    if (!a.bGammaOn && !b.bGammaOn) return true;                           // 20261007 ZJH Gamma 都关：相同（BV「两者使用的环境 Gamma 转换一致」）
    return a.bGammaOn == b.bGammaOn && std::fabs(a.dGamma - b.dGamma) <= 0.001;   // 20261007 ZJH 开关相同且 γ 相差 ≤0.001
}

// 20261031 ZJH 共用相机的各位置由谁做取图变换：自己变换，或沿用前面某个位置的
QHash<int, AlignTransferSource> alignTransferSources(const QVector<AlignPosTransferKey>& vecPos, bool bSearchShutter) {
    QHash<int, AlignTransferSource> mapOut;            // 20261007 ZJH 位置号 → 来源
    QMap<int, QVector<int>> mapCamIdx;                 // 20261007 ZJH 相机号 → 用它的位置在 vecPos 里的下标
    for (int i = 0; i < vecPos.size(); ++i) mapCamIdx[vecPos.at(i).nCam].push_back(i);   // 20261007 ZJH 按相机归组
    // 20261031 ZJH 逐台相机
    for (auto itCam = mapCamIdx.begin(); itCam != mapCamIdx.end(); ++itCam) {
        QVector<int>& vecIdx = itCam.value();          // 20261007 ZJH 这台相机的位置（下标）
        // 20261007 ZJH 位置号升序（BV 采集回调按位置号顺序处理）
        std::sort(vecIdx.begin(), vecIdx.end(), [&vecPos](int a, int b) { return vecPos.at(a).nPos < vecPos.at(b).nPos; });
        QVector<int> vecSelf;                          // 20261007 ZJH 本帧自己变换过的位置（下标）：开了切曝光时后面的位置在这里面找
        // 20261031 ZJH 按位置号顺序逐个位置
        for (int n = 0; n < vecIdx.size(); ++n) {
            const AlignPosTransferKey& k = vecPos.at(vecIdx.at(n));   // 20261007 ZJH 这个位置
            // 20261007 ZJH 第一个位置：自己变换
            if (n == 0) {
                mapOut.insert(k.nPos, AlignTransferSource{k.nPos, false});  // 20261031 ZJH 第一个位置自己变换
                vecSelf.push_back(vecIdx.at(n));  // 20261031 ZJH 记进本帧自己变换过的位置
                continue;
            }
            // 20261007 ZJH 没开搜索切曝光：无条件拷第一个位置的图（B:35173-35175 / 35401-35404）
            if (!bSearchShutter) {
                mapOut.insert(k.nPos, AlignTransferSource{vecPos.at(vecIdx.first()).nPos, false});  // 20261031 ZJH 沿用这台相机第一个位置的变换
                continue;
            }
            int nSame = -1;                            // 20261007 ZJH 找到的可拷位置（−1 = 没有）
            // 20261007 ZJH 开了：在本帧已自己变换过的位置里按位置号升序找第一个相同的（GetSameTransferPosIndex，B:35642-35660）
            for (int s : vecSelf) {
                if (alignCamTransferSame(vecPos.at(s), k)) {  // 20261031 ZJH 预处理与 Gamma 相同
                    nSame = vecPos.at(s).nPos;         // 20261007 ZJH 记下它的位置号
                    break;                             // 20261007 ZJH 取第一个
                }
            }
            // 20261007 ZJH 找到：沿用；找不到：自己变换，并成为后面位置可拷的对象
            if (nSame >= 0) {
                mapOut.insert(k.nPos, AlignTransferSource{nSame, true});  // 20261031 ZJH 沿用找到的那个位置
            } else {  // 20261031 ZJH 没有相同的
                mapOut.insert(k.nPos, AlignTransferSource{k.nPos, false});  // 20261031 ZJH 自己变换
                vecSelf.push_back(vecIdx.at(n));  // 20261031 ZJH 成为后面位置可拷的对象
            }
        }
    }
    return mapOut;   // 20261007 ZJH 交回
}

// 20261031 ZJH 生成的位置工位名：工位名加位置序号（从 1 起）
QString alignImportStationName(const QString& strWorkstation, int nPosition) {
    return QStringLiteral("%1-位置%2").arg(strWorkstation).arg(nPosition + 1);   // 20261006 ZJH "WS0-位置1"（数据：进方案与结果表键）  // i18n: skip
}

// 20261031 ZJH BV 配置导入：读目录、生成位置工位与模板、落盘运行数据与资产，失败什么都不动
bool importBvAlign(const QString& strVsConfigDir, const AlignImportOptions& opt, const vision::ToolRegistry& registry,
                   vision::Solution* pSolution, AlignAssembler* pAlign, ui::AlignImportOutcome* pOut) {
    ui::AlignImportOutcome out;   // 20261006 ZJH 结果（最后整体交出）
    // 20261006 ZJH 统一的失败出口：方案与运行数据此时都没动
    const auto fnFail = [&out, pOut](const QString& strErr) {
        out.bOk = false;         // 20261006 ZJH 失败
        out.strError = strErr;   // 20261006 ZJH 摘要
        // 20261006 ZJH 调用方要结果才写
        if (pOut != nullptr) {
            *pOut = out;         // 20261031 ZJH 交出结果
        }
        QZ_LOGW(kLogTag, QStringLiteral("BV 导入失败：%1").arg(strErr));  // 20261031 ZJH 留痕
        return false;            // 20261006 ZJH 交回假
    };
    // 20261006 ZJH 一条警告：进报告（带出处）也进 lstWarnings（界面单列）
    const auto fnWarn = [&out](const QString& strWhere, const QString& strMsg) {
        out.report.add(align::BvImportItemKind::Warning, strWhere, strMsg);   // 20261006 ZJH 报告
        out.lstWarnings << (strWhere.isEmpty() ? strMsg : QCoreApplication::translate("quartz::app::AlignImport", "%1：%2").arg(strWhere, strMsg));   // 20261006 ZJH 单列
    };
    // 20261006 ZJH 防御：没有方案
    if (pSolution == nullptr) {
        return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "没有方案，无法导入"));  // 20261031 ZJH 交出原因
    }
    // 20261006 ZJH 节点插件没加载：生成的工位装不起来，也做不了重训校验
    if (!registry.has(QLatin1String(kBvRoughType)) || !registry.has(QLatin1String(kImageSourceType))) {
        // 20261031 ZJH 交出原因：插件没加载
        return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "没有加载 BV 粗定位或图像源插件，无法生成位置工位"));
    }
    const QString strRecipes = opt.strRecipesDir.isEmpty() ? foundation::Paths::recipes() : opt.strRecipesDir;   // 20261006 ZJH 运行数据与资产的根
    // ------------------------------------------------------------------ ① 读 BV 目录（只读）
    align::BvImportOptions io;                        // 20261006 ZJH 导入器选项
    io.bAllowUnsupported = opt.bAllowUnsupported;     // 20261006 ZJH 不支持项放不放行
    io.bMergeSameEndpoint = opt.bMergeSameEndpoint;   // 20261006 ZJH 同端点合不合通道
    align::BvImportResult res;                        // 20261006 ZJH 导入结果
    QString strErr;                                   // 20261006 ZJH 原因
    // 20261006 ZJH 导入器失败：报告里列着全部原因
    if (!align::BvConfigImporter::importDir(strVsConfigDir, io, &res, &strErr)) {
        out.report = res.report;   // 20261006 ZJH 原因清单
        return fnFail(strErr);     // 20261031 ZJH 交出导入器的原因
    }
    out.report = res.report;   // 20261006 ZJH 之后的警告接着往里加
    const QString strRoot = res.strSourceDir;   // 20261006 ZJH VSConfig 绝对路径（模板相对路径的根）
    // 20261006 ZJH 防御：工位与运行数据一一对应（导入器的约定）
    if (res.vecData.size() != res.config.vecWorkstations.size()) {
        // 20261031 ZJH 交出原因：工位数与运行数据份数不等
        return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "导入器给的工位数 %1 与运行数据份数 %2 不等").arg(res.config.vecWorkstations.size()).arg(res.vecData.size()));
    }
    // ------------------------------------------------------------------ ②③ 选来源品种、读模板、生成位置工位（全在内存与旁路里）
    vision::Solution next = *pSolution;                  // 20261006 ZJH 在副本上改，全部成功才换回去
    const QString strPrefix = vision::assetPrefixOf(next);   // 20261006 ZJH 资产前缀（老方案 "assets"，配方自己的目录）
    // 20261031 ZJH 资产旁路目录：资产前缀下以点开头、带随机 UUID 后缀的临时目录，成败都会删
    const QString strStaging = strRecipes + QLatin1Char('/') + strPrefix + QStringLiteral("/.bvimport-assets-")
                             + QUuid::createUuid().toString(QUuid::WithoutBraces);   // 20261006 ZJH 资产旁路目录
    CreatedDirsGuard guardCreated;                       // 20261006 ZJH 评审 m12：本次建出来的目录，返回时空的删掉（声明在旁路守卫之前）
    DirGuard guardStaging{strStaging};                   // 20261006 ZJH 无论成败最后删掉旁路
    std::vector<AssetMove> vecMoves;                     // 20261006 ZJH 要搬的资产
    QVector<vision::StationDef> vecNewStations;          // 20261006 ZJH 生成的位置工位
    QSet<QString> setNewStations;                        // 20261006 ZJH 它们的名字
    QHash<QString, QJsonObject> mapNewCameras;           // 20261006 ZJH 要新建的相机条目（名字 → 段）
    QHash<QString, QString> mapSerialCamera;             // 20261006 ZJH 序列号 → 相机名（本次导入里已经定过的）
    QHash<QString, QByteArray> mapDigest;                // 20261006 ZJH 文件摘要缓存
    int nTemplates = 0;                                  // 20261006 ZJH 装进节点的模板数（报告用；P1-7 起全部品种合计）
    // 20261006 ZJH P1-7 读模板的缓存：「工具类型:Model.xml 摘要:Model.bmp 摘要」→ 读、校、训的结局。BV「复制品种」后各品种的模板常逐字相同，
    // 同一份内容只读、校、训一次（loadModelDir 只读这两个文件，内容一样结局就一样）
    struct LoadCache {
        TplLoaded t;                 // 20261006 ZJH 结局（tpl.strRefImage 是第一次读到的那份 Model.bmp，取用时换成本份的）
        bool bTrainFailed = false;   // 20261006 ZJH 重训失败
    };
    QHash<QString, LoadCache> mapLoaded;   // 20261006 ZJH 内容键 → 结局
    QSet<QString> setStaged;               // 20261006 ZJH P1-7 已拷进旁路的文件（同名 = 同内容，只拷一次）
    QSet<QString> setMoveFinal;            // 20261006 ZJH P1-7 已在待搬表里的正式路径（同名只搬一次：同内容只存一份）
    // 20261006 ZJH P1-7 读一个模板（带缓存）。只在第一次真读时把 loadModelDir 的「照导但要告知」事项记进报告（同内容不重复记）
    const auto fnLoad = [&](const align::BvTemplateRef& ref, bool* pbTrainFailed) -> TplLoaded {
        const QString strXml = QFileInfo(strRoot + QLatin1Char('/') + ref.strModelXml).absoluteFilePath();       // 20261006 ZJH 这份 Model.xml
        const QString strBmp = QFileInfo(QFileInfo(strXml).absolutePath() + QStringLiteral("/Model.bmp")).absoluteFilePath();   // 20261006 ZJH 同目录的 Model.bmp
        // 20261031 ZJH 内容键：工具类型加两个文件的摘要
        const QString strKey = QStringLiteral("%1:%2:%3").arg(ref.nToolType)
                                   .arg(QString::fromLatin1(fileDigest(strXml, &mapDigest).toHex()), QString::fromLatin1(fileDigest(strBmp, &mapDigest).toHex()));   // 20261006 ZJH 内容键
        const auto it = mapLoaded.constFind(strKey);   // 20261006 ZJH 读过没有
        // 20261006 ZJH 读过：照搬结局，记录与训练图换成本份的（内容相同，资产名也相同）
        if (it != mapLoaded.constEnd()) {
            TplLoaded t = it->t;                        // 20261006 ZJH 拷一份
            t.ref = ref;                                // 20261006 ZJH 本份的记录
            if (t.bUsable) t.tpl.strRefImage = strBmp;  // 20261006 ZJH 本份的训练图
            *pbTrainFailed = it->bTrainFailed;          // 20261006 ZJH 重训结局
            return t;                                   // 20261006 ZJH 交回
        }
        QStringList lstNotes;        // 20261006 ZJH 照导但要告知
        bool bTrainFailed = false;   // 20261006 ZJH 重训失败
        TplLoaded t = loadTemplate(ref, strRoot, registry, &lstNotes, &bTrainFailed);   // 20261006 ZJH 读 + 校 + 训
        // 20261006 ZJH 近似说明进报告（「Model.pts 不导入」是每份都有的固定说明，汇总一条，不逐份记）
        for (const QString& strNote : lstNotes) {
            if (!strNote.contains(QLatin1String("Model.pts"))) {                        // 20261031 ZJH 固定说明不逐份记
                out.report.add(align::BvImportItemKind::Warning, ref.strModelXml, strNote);  // 20261031 ZJH 别的说明逐条进报告
            }
        }
        mapLoaded.insert(strKey, LoadCache{t, bTrainFailed});   // 20261006 ZJH 记缓存
        *pbTrainFailed = bTrainFailed;                          // 20261006 ZJH 交回重训结局
        return t;                                               // 20261006 ZJH 交回
    };
    // 20261006 ZJH P1-7 品种下标表 → 「1, 3, 5」（界面口径 1 起；空 = 「无」）
    const auto fnProductList = [](const QList<int>& lst) {
        QStringList lstText;   // 20261006 ZJH 文字
        for (int p : lst) lstText << QString::number(p + 1);  // 20261031 ZJH 品种号从 1 起
        return lstText.isEmpty() ? QCoreApplication::translate("quartz::app::AlignImport", "无") : lstText.join(QStringLiteral(", "));  // 20261031 ZJH 交回文字，没有品种写「无」
    };
    // 20261006 ZJH 方案里已有相机的序列号 → 名字（复用：同一台相机不建两个条目）
    for (auto it = next.cameras.constBegin(); it != next.cameras.constEnd(); ++it) {
        const QString strSerial = it.value().toObject().value(QStringLiteral("serial")).toString();   // 20261006 ZJH 序列号
        if (!strSerial.isEmpty() && !mapSerialCamera.contains(strSerial)) {  // 20261031 ZJH 有序列号且还没记过
            mapSerialCamera.insert(strSerial, it.key());   // 20261006 ZJH 记下
        }
    }
    // 20261006 ZJH 一个 BV 相机 → 方案里的相机名（见 AlignImportOptions::mapCameras）
    const auto fnCamera = [&](const align::AlignWorkstationConfig& ws, int nCam) -> QString {
        const QString strKey = alignImportCameraKey(ws.strName, nCam);   // 20261006 ZJH "WS0#0"
        // 20261006 ZJH 调用方指定了：照用
        if (opt.mapCameras.contains(strKey)) {
            return opt.mapCameras.value(strKey);   // 20261031 ZJH 用调用方指定的相机名
        }
        QJsonObject oCam = camParamOf(ws, nCam);   // 20261006 ZJH 这台相机的 BV 参数
        QString strDeviceId = oCam.value(QStringLiteral("DeviceID")).toString();   // 20261006 ZJH 「型号(序列号)」
        // 20261006 ZJH 自己没写 DeviceID、是共享相机的「副」（ShareCamType = 2）：按 ShareCam0 指向的源平台相机找（BV 共享目标借用源平台的相机，04 §3.6）
        if (strDeviceId.trimmed().isEmpty() && oCam.value(QStringLiteral("ShareCamType")).toString().trimmed() == QLatin1String("2")) {
            const QJsonObject oShare = oCam.value(QStringLiteral("ShareCam0")).toObject();                       // 20261006 ZJH 指向
            const int nSrcWs = oShare.value(QStringLiteral("SharePlatformIndex")).toString().toInt();            // 20261006 ZJH 源平台序号 g
            const int nSrcCam = oShare.value(QStringLiteral("ShareCameraIndex")).toString().toInt();             // 20261006 ZJH 源相机号
            for (const align::AlignWorkstationConfig& src : res.config.vecWorkstations) {                        // 20261031 ZJH 在全部 BV 工位里找源平台
                if (src.nBvIndex == nSrcWs) {  // 20261031 ZJH 是源平台
                    strDeviceId = camParamOf(src, nSrcCam).value(QStringLiteral("DeviceID")).toString();   // 20261006 ZJH 源的 DeviceID
                }
            }
        }
        QString strModel;    // 20261006 ZJH 型号
        QString strSerial;   // 20261006 ZJH 序列号
        // 20261006 ZJH 认不出序列号：建一个序列号写成占位符的相机——装配时打不开、当场点名，绝不「序列号空 = 打开第一台」开到别的相机上
        if (!parseDeviceId(strDeviceId, &strModel, &strSerial)) {
            const QString strName = QStringLiteral("BvCam_%1_%2").arg(safeName(ws.strName)).arg(nCam);   // 20261006 ZJH 名字
            QJsonObject cam;                                                  // 20261006 ZJH 段
            cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));       // 20261006 ZJH P1 只有海康插件
            cam.insert(QStringLiteral("serial"), QStringLiteral("BV-NO-DEVICEID-%1-%2").arg(safeName(ws.strName)).arg(nCam));   // 20261006 ZJH 占位序列号
            mapNewCameras.insert(strName, cam);                               // 20261006 ZJH 新建
            // 20261031 ZJH 告警：点名相机号与占位相机名
            fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "相机 %1 没有可用的 DeviceID：按占位序列号建了相机「%2」，装配时会报打不开，请在设备窗口改成实机序列号").arg(nCam).arg(strName));
            return strName;   // 20261006 ZJH 交回
        }
        // 20261006 ZJH 序列号见过（方案里已有、或本次已建）：复用
        if (mapSerialCamera.contains(strSerial)) {
            return mapSerialCamera.value(strSerial);  // 20261031 ZJH 复用已定过的相机名
        }
        QString strName = QStringLiteral("BvCam_%1").arg(safeName(strSerial));   // 20261006 ZJH 名字带序列号，重导时稳定
        // 20261006 ZJH 名字被占（方案里同名但序列号不同）：换一个空名
        if (next.cameras.contains(strName) || mapNewCameras.contains(strName)) {
            strName = next.freeCameraName(strName + QLatin1Char('_'));           // 20261031 ZJH 换一个方案里没用过的名字
        }
        QJsonObject cam;                                              // 20261006 ZJH 段
        cam.insert(QStringLiteral("brand"), QStringLiteral("Hik"));   // 20261006 ZJH P1 只有海康插件
        cam.insert(QStringLiteral("serial"), strSerial);              // 20261006 ZJH 按序列号打开
        mapNewCameras.insert(strName, cam);                           // 20261006 ZJH 新建
        mapSerialCamera.insert(strSerial, strName);                   // 20261006 ZJH 记下
        // 20261006 ZJH 不是海康型号前缀：品牌按海康填（P1 只有海康插件），提示核对
        if (!strModel.isEmpty() && !strModel.startsWith(QLatin1String("MV-"))) {
            // 20261031 ZJH 告警：点名相机号与型号
            fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "相机 %1 的型号 %2 不是海康 MV- 前缀：品牌按海康填写（P1 只有海康相机插件），请在设备窗口核对").arg(nCam).arg(strModel));
        }
        return strName;   // 20261006 ZJH 交回
    };
    // 20261031 ZJH 逐个 BV 工位生成位置工位
    for (int w = 0; w < res.config.vecWorkstations.size(); ++w) {
        align::AlignWorkstationConfig& ws = res.config.vecWorkstations[w];   // 20261006 ZJH 这个 BV 工位（位置映射写回这里）
        align::AlignStoreData& data = res.vecData[w];                        // 20261006 ZJH 它的运行数据（品种登记写回这里）
        // 20261006 ZJH 这个工位的模板记录：按（品种, 类, 位置）分组，组内按候补号排
        QHash<QString, QVector<align::BvTemplateRef>> mapGroup;   // 20261006 ZJH 「品种|类|位置」→ 记录
        QSet<int> setTplProducts;                                  // 20261006 ZJH 有 P1 模板的品种
        QHash<QString, int> mapOtherKinds;                         // 20261006 ZJH P1 不用的模板类 → 份数（来源品种之外也算，报告用）
        // 20261031 ZJH 把属于这个工位的模板记录按（品种, 类, 位置）归组
        for (const align::BvTemplateRef& ref : res.vecTemplates) {
            // 20261006 ZJH 别的工位的：跳过
            if (ref.strWorkstation != ws.strName) {
                continue;
            }
            bool bP1 = false;   // 20261006 ZJH 是不是装进位置工位的四类之一（20261006 ZJH P2-3 加虚拟对象）
            for (const MarkKind& k : kMarkKinds) {  // 20261031 ZJH 逐类看是不是四类之一
                bP1 = bP1 || ref.strKind == QLatin1String(k.szBvKind);  // 20261031 ZJH 类名对上任一类即是
            }
            // 20261006 ZJH 关联 / 检测：不装（P2-3 起虚拟对象装进位置工位）
            if (!bP1) {
                mapOtherKinds[ref.strKind] += 1;  // 20261031 ZJH 按类计份数
                continue;
            }
            mapGroup[QStringLiteral("%1|%2|%3").arg(ref.nProduct).arg(ref.strKind).arg(ref.nPos)].push_back(ref);   // 20261006 ZJH 归组
            setTplProducts.insert(ref.nProduct);   // 20261006 ZJH 这个品种有模板
        }
        for (auto it = mapGroup.begin(); it != mapGroup.end(); ++it) {  // 20261031 ZJH 逐组按候补号排序
            std::sort(it->begin(), it->end(), [](const align::BvTemplateRef& a, const align::BvTemplateRef& b) { return a.nCandidate < b.nCandidate; });   // 20261006 ZJH 候补号升序
        }
        // 20261006 ZJH P1 不用的模板类：一类一条说明
        for (auto it = mapOtherKinds.cbegin(); it != mapOtherKinds.cend(); ++it) {
            // 20261031 ZJH 一类一条说明：份数与归属阶段
            out.report.add(align::BvImportItemKind::Marked, ws.strName,
                           QCoreApplication::translate("quartz::app::AlignImport", "%1 模板 %2 份没装进位置工位（关联标定归 P6、检测归 P5）").arg(it.key()).arg(it.value()));
        }
        // 20261006 ZJH P1-7 有模板的品种（升序）：每个都装进位置工位的节点（品种模板），引擎按当前品种选用（D-102，撤销 D-084 的「只装来源品种」）
        QList<int> lstTplProducts(setTplProducts.cbegin(), setTplProducts.cend());   // 20261006 ZJH 有模板的品种
        std::sort(lstTplProducts.begin(), lstTplProducts.end());                     // 20261006 ZJH 升序（报告与 JSON 键序稳定）
        // 20261006 ZJH 顶层模板（画布上编辑、product = −1 时用的那一套）取哪个品种：当前品种有模板就是它，否则有模板的下标最小的品种。
        // 只决定画布上看到哪一套，对位不用顶层（引擎每拍下发当前品种）
        const int nCurrent = data.products.nCurrentIndex;   // 20261006 ZJH 当前品种
        int nSource = -1;                                   // 20261006 ZJH 顶层取的品种（−1 = 整个工位没有 P1 模板）
        if (setTplProducts.contains(nCurrent)) {            // 20261031 ZJH 当前品种有模板
            nSource = nCurrent;   // 20261006 ZJH 当前品种
        } else if (!lstTplProducts.isEmpty()) {             // 20261031 ZJH 当前品种没有：取有模板的第一个
            nSource = lstTplProducts.first();   // 20261006 ZJH 下标最小的
        }
        // ---- 20261007 ZJH P2-4b 先读全部位置的取图变换（CamDisp）：值不对整次失败（什么都还没动）----
        QHash<int, PosTransfer> mapTransfer;   // 20261007 ZJH 位置号 → 这个位置自己的取图变换
        // 20261031 ZJH 逐个位置读 CamDisp 算取图变换
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {
            PosTransfer pt;                    // 20261007 ZJH 这个位置的
            QStringList lstWarn;               // 20261007 ZJH 它的告警
            QString strTransferErr;            // 20261007 ZJH 失败原因
            // 20261007 ZJH 读不了：整次失败
            if (!camDispTransferOf(pos.extra.value(QStringLiteral("bvCamDisp")).toObject(), pos.nIndex, &pt, &lstWarn, &strTransferErr)) {
                // 20261031 ZJH 点名工位与读不了的原因
                return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "工位 %1：%2").arg(ws.strName, strTransferErr));
            }
            for (const QString& strW : lstWarn) fnWarn(ws.strName, strW);   // 20261007 ZJH 告警逐条
            mapTransfer.insert(pos.nIndex, pt);                               // 20261007 ZJH 记下
        }
        // ---- 20261007 ZJH P2-4b 评审 M2（D-183 订正，§4.1 第 4 条【兼】）：共用一台相机的几个位置，BV 实际用谁变换好的图（采集回调 ImageProcess，
        // 搜索分支 B:35024-35176、显示分支 B:35247-35424；同一相机各位置帧计数同步递增 B:35004-35009，位置号小的先处理）：
        //   · 第一个位置（位置号最小）自己变换；
        //   · 没开「搜索切曝光」：后面的位置无条件拷第一个位置的图（B:35173-35175 / 35401-35404）——整套用第一个位置的变换；
        //   · 开了：在本帧已经自己变换过的位置里（位置号升序）找预处理与 Gamma 都相同的那个，拷它的图（B:35123-35129 / 35357-35364，
        //     IsCamTransferSame 不比旋转 / 镜像）；找不到才自己变换（并成为后面位置可拷的对象）。
        // 于是 BV 里后一位置的 Model.bmp（从显示图取）与 FCLB 求出的 H 都落在那个位置的变换坐标系里——导入按这条规则算出每个位置的**有效变换**
        // 写进节点（缺省照 BV），并点名被忽略的值；修正开关 bOwnPosTransfer 打开时各位置用自己的（BV 训的模板与标定须重做，告警说明）。
        // 静态近似（差异登记表 D-195）：BV 只请求后一位置、而第一个位置这一拍不是显示帧时，后一位置按自己的参数变换；引擎按（位置, 候补）每拍
        // 下发的 Gamma（D-082）也可能让「Gamma 是否相同」随候补变——导入期按 CamDisp 静态判定 ----
        // 20261007 ZJH P2-5b：规则抽成纯函数 alignTransferSources（三个以上位置共用一台相机那一支有用例），这里只把每个位置的比对键交给它
        QVector<AlignPosTransferKey> vecKeys;   // 20261007 ZJH 每个位置的相机号、预处理原值、Gamma
        // 20261031 ZJH 逐个位置收比对键
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {
            const PosTransfer pt = mapTransfer.value(pos.nIndex);   // 20261007 ZJH 这个位置自己的
            AlignPosTransferKey key;                                // 20261007 ZJH 比对键
            key.nPos = pos.nIndex;                                  // 20261007 ZJH 位置号
            key.nCam = pos.nCamIndex;                               // 20261007 ZJH 相机号
            key.arrPreRaw = pt.arrPreRaw;                           // 20261007 ZJH 预处理五项原值
            key.bGammaOn = pt.bGammaOn;                             // 20261007 ZJH Gamma 开关
            key.dGamma = pt.dGamma;                                 // 20261007 ZJH Gamma 原值
            vecKeys.push_back(key);                                 // 20261007 ZJH 收下
        }
        const QHash<int, AlignTransferSource> mapSrc = alignTransferSources(vecKeys, ws.options.bSearchShutter);   // 20261007 ZJH 每个位置的来源
        QHash<int, int> mapSource;             // 20261007 ZJH 位置号 → BV 里它实际用哪个位置的变换（自己 = 自己）
        QHash<int, bool> mapByShutter;         // 20261007 ZJH 位置号 → 沿用是不是因为「搜索切曝光」开着且预处理与 Gamma 相同（假 = 因为没开）
        for (auto it = mapSrc.cbegin(); it != mapSrc.cend(); ++it) {  // 20261031 ZJH 拆成来源与原因两张表
            mapSource.insert(it.key(), it->nSource);                // 20261007 ZJH 来源
            mapByShutter.insert(it.key(), it->bByShutter);          // 20261007 ZJH 原因
        }
        QHash<int, PosTransfer> mapEffective;  // 20261007 ZJH 位置号 → 写进节点的变换（缺省 = BV 有效变换；修正开关开 = 自己的）
        // 20261031 ZJH 逐个位置定下写进节点的变换，沿用时告警
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {
            const int k = pos.nIndex;                                   // 20261007 ZJH 位置号
            const int s = mapSource.value(k, k);                        // 20261007 ZJH BV 里的来源
            const PosTransfer ptOwn = mapTransfer.value(k);             // 20261007 ZJH 自己的
            const PosTransfer ptSrc = mapTransfer.value(s);             // 20261007 ZJH 来源的
            mapEffective.insert(k, opt.bOwnPosTransfer ? ptOwn : ptSrc);   // 20261007 ZJH 写进节点的
            // 20261007 ZJH 自己就是来源，或沿用与否节点上看不出差别：不告警
            if (s == k || sameNodeTransfer(ptOwn, ptSrc)) {
                continue;
            }
            // 20261007 ZJH 沿用的原因（点名给人看）
            const QString strWhy = mapByShutter.value(k)
                                       ? QCoreApplication::translate("quartz::app::AlignImport", "开了「搜索切曝光」且预处理与 Gamma 都与位置 %1 相同（BV 不比旋转 / 镜像）").arg(s + 1)
                                       : QCoreApplication::translate("quartz::app::AlignImport", "没开「搜索切曝光」");
            // 20261007 ZJH 缺省（照 BV）：点名被忽略的值；修正开关开：点名须重训重标
            if (!opt.bOwnPosTransfer) {
                // 20261031 ZJH 告警：点名被忽略的取图变换，提示修正开关
                fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 与位置 %2 共用相机 %3，%4：BV 里位置 %1 直接用位置 %2 变换好的图——位置 %1 自己的取图变换（%5）被忽略，"
                                                                                     "按位置 %2 的（%6）导入（差异登记表 D-183）；要各用各的，导入时打开修正开关「共用相机的位置各用自己的取图变换」，并重训模板、重做标定")
                                       .arg(k + 1).arg(s + 1).arg(pos.nCamIndex).arg(strWhy, describeTransfer(ptOwn), describeTransfer(ptSrc)));
            } else {  // 20261031 ZJH 修正开关开着：各用自己的
                // 20261031 ZJH 告警：说明须重训模板、重做标定
                fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 与位置 %2 共用相机 %3，%4：修正开关打开，位置 %1 按自己的取图变换（%5）导入；BV 里它沿用位置 %2 的（%6）——"
                                                                                     "从 BV 导入的模板图与标定都在位置 %2 的变换坐标系里，须重训模板、重做标定（差异登记表 D-183）")
                                       .arg(k + 1).arg(s + 1).arg(pos.nCamIndex).arg(strWhy, describeTransfer(ptOwn), describeTransfer(ptSrc)));
            }
        }
        // 20261006 ZJH 逐个位置：读模板、生成位置工位
        for (align::AlignPositionConfig& pos : ws.vecPositions) {
            const QString strStation = alignImportStationName(ws.strName, pos.nIndex);   // 20261006 ZJH 位置工位名
            vision::StationDef def;                                                       // 20261006 ZJH 位置工位
            def.strName = strStation;                                                     // 20261006 ZJH 名字
            def.lstCameras = QStringList{fnCamera(ws, pos.nCamIndex)};                    // 20261006 ZJH 相机（位置 ↔ 相机号）
            def.trigger = vision::TriggerMode::Software;                                  // 20261006 ZJH 一律软触发（由对位引擎独占触发，R-019）
            def.nTriggerTimeoutMs = kAlignImportTriggerTimeoutMs;                         // 20261006 ZJH 等帧 1000 ms
            def.extra.insert(QLatin1String(kAlignImportGeneratedKey), true);             // 20261006 ZJH 评审 M2：导入生成的标记（重导入据此判断能不能删）
            vision::FlowNode src;                                                         // 20261006 ZJH 图像源
            src.strName = QString::fromUtf8(kAlignImportSourceNode);                          // 20261006 ZJH 名字（BV 粗定位缺省 imageFrom 就是它）
            src.strType = QLatin1String(kImageSourceType);                                // 20261006 ZJH 类型
            src.params.set(QStringLiteral("source"), QStringLiteral("camera"));           // 20261006 ZJH 相机采集
            src.params.set(QStringLiteral("toGray"), false);                              // 20261006 ZJH 不在这里转灰：彩色图交给节点按 BV 公式 ⌊(R+2G+B)/4⌋ 转（S-NUM-08）
            src.dPosX = kNodeLeftX;                                                       // 20261006 ZJH 画布摆放
            src.dPosY = kNodeTopY;  // 20261031 ZJH 画布摆放 y
            def.flow.nodes.push_back(src);                                                // 20261006 ZJH 收进
            // 20261006 ZJH 位置的软件 Gamma：BV CamDisp<k>（GammaCorrectionEnable / Gamma）= 位置工位自己的设置（引擎按模板切 Gamma 时临时盖掉）。
            // 20261007 ZJH P2-4b 开关按 BV 的 BOOL 口径（非 0 即开）；评审 M2：取有效变换那个位置的（共用相机沿用时是来源位置的），越界告警已在读 CamDisp 时逐位置给过
            const PosTransfer ptEff = mapEffective.value(pos.nIndex);   // 20261007 ZJH 这个位置写进节点的变换
            const double dGamma = ptEff.dNodeGamma;                     // 20261006 ZJH 节点的软件 Gamma（关 = 1）
            // 20261007 ZJH P2-4b（D-087 订正）：旋转 / 镜像 / 形态学预处理改为支持——写进这个位置工位里每个定位节点的节点级参数（下面建节点处）
            const QVariantMap mTransfer = bv::transferToParams(ptEff.t);   // 20261007 ZJH 这个位置的取图变换参数（评审 M2：有效变换）
            int nHave = 0;          // 20261006 ZJH 这个位置的 P1 模板份数（P1-7：按位置、全部品种合计）
            int nUsable = 0;        // 20261006 ZJH 其中可用的（同上，全部品种合计）
            QStringList lstWhy;     // 20261006 ZJH 不可用的原因（失败时点名）
            int nRow = 0;           // 20261006 ZJH 定位节点在画布上的行
            // 20261031 ZJH 逐类 Mark 建定位节点
            for (const MarkKind& k : kMarkKinds) {
                const QString strNode = QString::fromUtf8(k.szNode);   // 20261006 ZJH 这一类的节点名（中文名：按 UTF-8 解，不能用 Latin1）
                const bool bCalibKind = QLatin1String(k.szTplKind) == QLatin1String(kTplKindCalib);   // 20261006 ZJH 是不是标定类
                // 20261007 ZJH P2-3 评审 m8：是不是虚拟对象类——虚拟对象示教拍照只用模板 0（候补区间 [0,0]），与标定类同口径
                const bool bVirtualKind = QLatin1String(k.szTplKind) == QLatin1String(kTplKindVirtual);
                QMap<int, KindSet> mapSets;                            // 20261006 ZJH P1-7 品种 → 这一类在这个位置的模板集（只收有可用模板的品种）
                // 20261006 ZJH P1-7 逐个有模板的品种（升序）：每个品种各读各的模板（BV 每个品种 Jobs/NNN/*Models、JobCalibs/NNN/CalibModels 各一套）
                for (int p : lstTplProducts) {
                    const QVector<align::BvTemplateRef> vecRefs = mapGroup.value(QStringLiteral("%1|%2|%3").arg(p).arg(QLatin1String(k.szBvKind)).arg(pos.nIndex));   // 20261006 ZJH 品种 p 这一类
                    // 20261006 ZJH 这个品种在这个位置没有这一类模板：不收（切到它时节点报未训练，BV 同样无效）
                    if (vecRefs.isEmpty()) {
                        continue;
                    }
                    KindSet set;                                       // 20261006 ZJH 品种 p 的模板集
                    // 20261006 ZJH 评审 m4：可用的模板与资产先记在本品种名下，确定收下才并进位置 / 全局（标定类模板 0 不可用时这个品种整类作废）
                    int nKindUsable = 0;                               // 20261006 ZJH 这个品种这一类可用的份数
                    std::vector<AssetMove> vecKindMoves;               // 20261006 ZJH 这个品种这一类要搬的资产
                    // 20261031 ZJH 逐份模板读、校、训，可用的放进槽并登记资产
                    for (const align::BvTemplateRef& ref : vecRefs) {
                        ++nHave;   // 20261006 ZJH 计数
                        bool bTrainFailed = false;                     // 20261006 ZJH 重训失败
                        TplLoaded t = fnLoad(ref, &bTrainFailed);      // 20261006 ZJH 读 + 校 + 训（P1-7：同一份内容只做一次）
                        // 20261006 ZJH 不可用：不装，记警告（只说这个品种的这份模板；该品种这个槽运行时报未训练 / 没配置）
                        if (!t.bUsable) {
                            // 20261031 ZJH 告警：点名模板与不可用的原因
                            fnWarn(ref.strModelXml, QCoreApplication::translate("quartz::app::AlignImport", "模板不可用，不装进位置工位：%1").arg(t.strWhy));
                            lstWhy << QCoreApplication::translate("quartz::app::AlignImport", "%1（%2）").arg(ref.strModelXml, t.strWhy);  // 20261031 ZJH 失败时点名用
                            continue;
                        }
                        // 20261006 ZJH 重训失败：照装、记警告（不算失败，hooks 约定）
                        if (bTrainFailed) {
                            // 20261031 ZJH 告警：照装但重训失败
                            fnWarn(ref.strModelXml, QCoreApplication::translate("quartz::app::AlignImport", "%1：照装进位置工位，节点运行时按未训练报错，请在画布上换训练图后重训").arg(t.strWhy));
                        }
                        // 20261006 ZJH 防御：候补号越界（导入器已滤过）
                        if (ref.nCandidate < 0 || ref.nCandidate >= bv::kBvCandidateCount) {
                            continue;
                        }
                        // 20261006 ZJH 评审 m8：资产按内容命名——Model.bmp 的 MD5（读不出来就没法命名：失败，什么都还没碰）
                        const QByteArray baDigest = fileDigest(t.tpl.strRefImage, &mapDigest);
                        if (baDigest.isEmpty()) {  // 20261031 ZJH 摘要为空表示读不出
                            // 20261031 ZJH 交出原因：训练图读不出
                            return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "模板训练图读不出来：%1").arg(QDir::toNativeSeparators(t.tpl.strRefImage)));
                        }
                        const QString strTag = QString::fromLatin1(baDigest.toHex().left(12));   // 20261006 ZJH 名字里的摘要（12 位十六进制 = 48 位）
                        ++nKindUsable;   // 20261006 ZJH 计数（本品种本类）
                        // 20261006 ZJH 资产：Model.bmp → 旁路 → <资产前缀>/<位置工位>/<节点>_M<j>_<摘要>.ref.bmp（相对 recipes；内容不同名字就不同，从不覆盖）
                        const QString strFileName = QStringLiteral("%1_M%2_%3.ref.bmp").arg(strNode).arg(ref.nCandidate).arg(strTag);   // 20261006 ZJH 文件名
                        t.strAssetRel = strPrefix + QLatin1Char('/') + strStation + QLatin1Char('/') + strFileName;                         // 20261006 ZJH 相对 recipes
                        const QString strStaged = strStaging + QLatin1Char('/') + strStation + QLatin1Char('/') + strFileName;             // 20261006 ZJH 旁路文件
                        // 20261006 ZJH P1-7 同名 = 同内容：别的品种已经拷进旁路就直接用（资产按内容去重，同内容只存一份，R-033）
                        if (!setStaged.contains(strStaged)) {
                            // 20261006 ZJH 建旁路目录并拷贝（失败：什么都还没碰，直接失败；建出来的目录由守卫收）
                            if (!mkpathTracked(QFileInfo(strStaged).absolutePath(), &guardCreated.lstDirs) || (QFile::exists(strStaged) && !QFile::remove(strStaged))
                                || !QFile::copy(t.tpl.strRefImage, strStaged)) {
                                // 20261031 ZJH 交出原因：拷贝的源与目的
                                return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "模板训练图拷不进旁路目录：%1 → %2").arg(QDir::toNativeSeparators(t.tpl.strRefImage), QDir::toNativeSeparators(strStaged)));
                            }
                            setStaged.insert(strStaged);   // 20261006 ZJH 记下：拷过了
                        }
                        AssetMove mv;                                                           // 20261006 ZJH 待搬
                        mv.strStaged = strStaged;                                               // 20261006 ZJH 旁路
                        mv.strFinal = strRecipes + QLatin1Char('/') + t.strAssetRel;            // 20261006 ZJH 正式位置
                        mv.baDigest = baDigest;                                                 // 20261006 ZJH 内容摘要（核正式位置上的同名文件）
                        vecKindMoves.push_back(mv);                                             // 20261006 ZJH 先记在本品种本类名下
                        t.tpl.strRefImage = t.strAssetRel;                                     // 20261006 ZJH 节点里存相对路径（方案能搬机器）
                        set.vecTpl[ref.nCandidate] = t.tpl;                                     // 20261006 ZJH 放进槽
                        set.vecPresent[ref.nCandidate] = true;                                  // 20261006 ZJH 槽有模板
                    }
                    // 20261006 ZJH 这个品种这一类一个可用模板都没有：不收（切到它时节点报未训练）
                    if (nKindUsable == 0) {
                        continue;
                    }
                    // 20261006 ZJH 模板 0 不可用而候补可用
                    if (!set.vecPresent[0]) {
                        // 20261006 ZJH 评审 m4：标定类——FCLB 恒用模板 0（候补区间 [0,0]），候补帮不上：这个品种的标定模板整类按不可用，不收
                        //（切到它标定这个位置时报标定模板无效），不计入「可用」，点名说清
                        if (bCalibKind) {
                            // 20261031 ZJH 告警：这个品种不装标定模板
                            fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "品种 %1 位置 %2 的标定模板 0 不可用：标定指令（FCLB）只用模板 0，候补模板帮不上——"
                                                                                                 "这个品种不装标定模板，切到它标定这个位置时报标定模板无效")
                                                   .arg(p + 1).arg(pos.nIndex + 1));
                            lstWhy << QCoreApplication::translate("quartz::app::AlignImport", "品种 %1 的标定模板 0 不可用（FCLB 只用模板 0）").arg(p + 1);   // 20261006 ZJH 失败时点名
                            continue;   // 20261006 ZJH 本品种的资产不搬、份数不计
                        }
                        // 20261007 ZJH P2-3 评审 m8：虚拟对象类——示教拍虚拟对象只用模板 0（BV ExecuteAlnVirtualObjectSearch(nPos, 0)），候补帮不上：
                        // 同标定类，这个品种的虚拟对象模板整类不收、点名（修前按目标 / 对象口径留空槽靠候补，示教永远拍不成）
                        if (bVirtualKind) {
                            // 20261031 ZJH 告警：这个品种不装虚拟对象模板
                            fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "品种 %1 位置 %2 的虚拟对象模板 0 不可用：虚拟对象示教只用模板 0，候补模板帮不上——"
                                                                                                 "这个品种不装虚拟对象模板，切到它拍虚拟对象时报虚拟对象定位工具无效")
                                                   .arg(p + 1).arg(pos.nIndex + 1));
                            lstWhy << QCoreApplication::translate("quartz::app::AlignImport", "品种 %1 的虚拟对象模板 0 不可用（示教只用模板 0）").arg(p + 1);   // 20261007 ZJH 失败时点名
                            continue;   // 20261007 ZJH 本品种的资产不搬、份数不计
                        }
                        // 20261006 ZJH 目标 / 对象：模板 0 留空槽（节点报未训练、照样试候补；BV 模板 0 加载失败同样只能靠候补）
                        fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "品种 %1 位置 %2 的「%3」模板 0 不可用：只能靠候补模板定位")
                                               .arg(p + 1).arg(pos.nIndex + 1).arg(strNode));
                        set.vecPresent[0] = true;   // 20261006 ZJH 模板 0 在模板集里恒存在（缺省参数、没有训练图）
                    }
                    nUsable += nKindUsable;      // 20261006 ZJH 本品种本类收下：可用份数并进位置
                    nTemplates += nKindUsable;   // 20261006 ZJH 装进节点的模板数
                    // 20261006 ZJH 本品种的资产并进待搬（同名的已在待搬表里就不重复：同内容只搬一份）
                    for (const AssetMove& mv : vecKindMoves) {
                        if (!setMoveFinal.contains(mv.strFinal)) {  // 20261031 ZJH 正式路径还没登记过
                            setMoveFinal.insert(mv.strFinal);   // 20261006 ZJH 记下
                            vecMoves.push_back(mv);             // 20261006 ZJH 待搬
                        }
                    }
                    mapSets.insert(p, set);   // 20261006 ZJH 收下这个品种的模板集
                }
                // 20261006 ZJH 这一类没有一个品种可用：不建节点，位置映射留空（引擎拍它时报定位工具无效，BV 同）
                if (mapSets.isEmpty()) {
                    continue;
                }
                // 20261006 ZJH 顶层（画布上编辑、product = −1 时用）：顶层品种有这一类就是它的，否则有这一类的下标最小的品种的
                const KindSet top = mapSets.contains(nSource) ? mapSets.value(nSource) : mapSets.first();
                vision::FlowNode node;                     // 20261006 ZJH 定位节点
                node.strName = strNode;                    // 20261006 ZJH 名字
                node.strType = QLatin1String(kBvRoughType);   // 20261006 ZJH 类型
                const QVariantMap mParams = bv::templatesToNodeParams(top.vecTpl, top.vecPresent, 0);   // 20261006 ZJH 顶层：模板 0 铺开、候补 1..4 进 candidates
                for (auto it = mParams.cbegin(); it != mParams.cend(); ++it) {  // 20261031 ZJH 逐键写进节点参数
                    node.params.set(it.key(), it.value());   // 20261006 ZJH 逐键
                }
                // 20261006 ZJH P1-7 品种模板：每个有可用模板的品种一套（节点按 product 选用、懒训练）；校验用的那份训练图一律置空（同 loadTemplate ②，只校参数不训练）
                QMap<int, QJsonObject> mapJson;        // 20261006 ZJH 品种 → 模板集（装进节点）
                QMap<int, QJsonObject> mapJsonCheck;   // 20261006 ZJH 品种 → 模板集（校验用，训练图置空）
                // 20261031 ZJH 逐个品种生成装进节点的与校验用的模板集
                for (auto it = mapSets.cbegin(); it != mapSets.cend(); ++it) {
                    mapJson.insert(it.key(), bv::templateSetToJson(it->vecTpl, it->vecPresent));   // 20261006 ZJH 装进节点的
                    QVector<bv::BvRoughTemplate> vecNoImage = it->vecTpl;                         // 20261006 ZJH 校验用副本
                    for (bv::BvRoughTemplate& tplNoImage : vecNoImage) {  // 20261031 ZJH 逐个模板清掉训练图
                        tplNoImage.strRefImage.clear();                                            // 20261006 ZJH 训练图置空
                    }
                    mapJsonCheck.insert(it.key(), bv::templateSetToJson(vecNoImage, it->vecPresent));   // 20261006 ZJH 校验用的
                }
                node.params.set(QStringLiteral("products"), bv::productsToParamText(mapJson));   // 20261006 ZJH 品种模板
                node.params.set(QStringLiteral("gamma"), dGamma);   // 20261006 ZJH 位置的软件 Gamma
                for (auto it = mTransfer.cbegin(); it != mTransfer.cend(); ++it) node.params.set(it.key(), it.value());   // 20261007 ZJH P2-4b 位置的取图变换
                node.dPosX = kNodeRightX;                            // 20261006 ZJH 画布摆放
                node.dPosY = kNodeTopY + kNodeRowDy * nRow;          // 20261031 ZJH 画布上按行往下排
                ++nRow;                                              // 20261006 ZJH 下一行
                // 20261006 ZJH 整份参数再交一个新节点校一遍——评审 m6：训练图一律置空（同 loadTemplate ②），只校参数、不训练。
                // 原来直接用 node.params：重导入时正式位置上已有同名资产，新节点首次 applyParams 读到它又训一遍（每份模板白训一次）
                QVector<bv::BvRoughTemplate> vecTplCheck = top.vecTpl;   // 20261006 ZJH 顶层校验用的副本
                for (bv::BvRoughTemplate& tplCheck : vecTplCheck) {  // 20261031 ZJH 逐个模板清掉训练图
                    tplCheck.strRefImage.clear();                    // 20261006 ZJH 训练图置空（模板 0 与候补都清）
                }
                abi::ParamSet psCheck;                               // 20261006 ZJH 校验用参数（除训练图外与节点参数逐键相同）
                const QVariantMap mCheck = bv::templatesToNodeParams(vecTplCheck, top.vecPresent, 0);  // 20261031 ZJH 顶层模板集转成节点参数（模板 0 与候补）
                for (auto it = mCheck.cbegin(); it != mCheck.cend(); ++it) {                      // 20261031 ZJH 逐键灌进校验参数
                    psCheck.set(it.key(), it.value());               // 20261006 ZJH 逐键
                }
                psCheck.set(QStringLiteral("products"), bv::productsToParamText(mapJsonCheck));   // 20261006 ZJH P1-7 品种模板同样要校
                psCheck.set(QStringLiteral("gamma"), dGamma);        // 20261006 ZJH 软件 Gamma 同样要校
                for (auto it = mTransfer.cbegin(); it != mTransfer.cend(); ++it) psCheck.set(it.key(), it.value());   // 20261007 ZJH P2-4b 取图变换同样要校
                std::unique_ptr<abi::ITool> pCheck = registry.create(QLatin1String(kBvRoughType));   // 20261006 ZJH 校验节点
                if (!pCheck || !pCheck->applyParams(psCheck, &strErr)) {                       // 20261031 ZJH 没有校验节点或节点拒收
                    // 20261031 ZJH 点名工位、位置、节点与拒收原因
                    return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "工位 %1 位置 %2 的「%3」节点参数被拒：%4").arg(ws.strName).arg(pos.nIndex + 1).arg(strNode, strErr));
                }
                def.flow.nodes.push_back(node);                                                // 20261006 ZJH 收进
                def.flow.edges.push_back(vision::FlowEdge{src.strName, strNode});            // 20261006 ZJH 图像源 → 定位节点
                // 20261006 ZJH 节点名写回位置映射
                if (QLatin1String(k.szTplKind) == QLatin1String(kTplKindTarget)) pos.target.strNode = strNode;
                else if (QLatin1String(k.szTplKind) == QLatin1String(kTplKindObject)) pos.object.strNode = strNode;           // 20261031 ZJH 对象类
                else if (QLatin1String(k.szTplKind) == QLatin1String(kTplKindVirtual)) pos.virtualObject.strNode = strNode;   // 20261006 ZJH P2-3 虚拟对象
                else pos.calib.strNode = strNode;  // 20261031 ZJH 剩下的是标定类
                // 20261006 ZJH P1-7 报告：这一类装了哪些品种（1 起）
                QStringList lstProd;   // 20261006 ZJH 品种号
                for (auto it = mapSets.cbegin(); it != mapSets.cend(); ++it) lstProd << QString::number(it.key() + 1);  // 20261031 ZJH 逐个品种号（从 1 起）
                // 20261031 ZJH 报告：这一类装了哪些品种的模板
                out.report.add(align::BvImportItemKind::Imported, ws.strName,
                               QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 的「%2」装了品种 %3 的模板（按当前品种选用；其余品种在这里没有模板，拍照 / 标定报未训练，BV 同样无效）")
                                   .arg(pos.nIndex + 1).arg(strNode, lstProd.join(QStringLiteral(", "))));
            }
            // 20261006 ZJH 有模板却一个都不可用：这个位置在 P1 什么都拍不了——整次导入失败（hooks 约定的唯一例外）
            if (nHave > 0 && nUsable == 0) {
                // 20261031 ZJH 交出原因：点名工位、位置与各份不可用的原因
                return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "工位 %1 位置 %2 的定位模板一个都不可用：%3").arg(ws.strName).arg(pos.nIndex + 1).arg(lstWhy.join(QCoreApplication::translate("quartz::app::AlignImport", "；"))));
            }
            // 20261006 ZJH 整个位置没有模板（BV 里就没有）：照建工位，提示（对应指令报定位工具无效）
            if (nHave == 0) {
                // 20261031 ZJH 告警：位置没有模板，只有图像源
                fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "位置 %1 没有目标 / 对象 / 标定模板：位置工位只有图像源，对应的拍照 / 标定指令会报定位工具无效").arg(pos.nIndex + 1));
            }
            pos.strStation = strStation;     // 20261006 ZJH 工位名写回位置映射
            vecNewStations.push_back(def);   // 20261006 ZJH 收进
            setNewStations.insert(strStation);   // 20261006 ZJH 记名字
        }
        // 20261006 ZJH P1-7 撤销 P1-5b 的④（模板与来源品种不同的品种登记进品种 extra、新品种登记写品种表顶层，D-084 / D-098）：
        // 全部品种的模板都装进了位置工位，引擎按当前品种选用；没有模板的品种由定位节点在拍照时报未训练（BV 同样报模板无效）
        // 20261006 ZJH 要辅助点的品种（2v2 方式 7/8；20261006 ZJH P2-2a 起还有 4v4 方式 1/3/8–11、5v5 方式 2/4；评审 m3 起还有 2v2 方式 3–6）：
        // 对位装配会按品种点名拒绝出不了的（R-002 / D-058），导入时先说清。
        // 20261007 ZJH P2-4a：不再一律按「BV 粗定位只出 aux0」——按每个位置生成的节点、每个品种的模板实际能出的辅助点核
        //（tools::bv::auxCapabilityOfNodeParams，与 AlignAssembler::checkAuxOutputs 同一函数、同一口径：101 只有 aux0，102 / 103 / 105 / 302 / 104 按输出模式）。
        // 20261007 ZJH 评审 M1：交集只算引擎可能试到的模板——模板 0（上面补的占位除外）+ 该侧品种开了候补且有效的候补（导入把 M0..M4 全装进节点、不看开关）
        QMap<QString, QStringList> mapAuxWarn;   // 20261007 ZJH 「位置|节点|要的|能出的|说明」→ 品种（1 起；同一句话的品种并起来说）
        const int nPosNum = ws.nPositionNum;     // 20261007 ZJH 位置数
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {   // 20261007 ZJH 逐个位置
            // 20261007 ZJH 这个位置生成的工位（上面刚建的）
            const auto itDef = std::find_if(vecNewStations.cbegin(), vecNewStations.cend(), [&pos](const vision::StationDef& d) { return d.strName == pos.strStation; });
            if (itDef == vecNewStations.cend()) {   // 20261007 ZJH 没找到：跳过
                continue;   // 20261007 ZJH 防御
            }
            const bool bObjectSide = !ws.bTargetObjectSeparate || pos.nIndex < nPosNum / 2;    // 20261007 ZJH 这个位置拍对象（同 AlignAssembler）
            const bool bTargetSide = !ws.bTargetObjectSeparate || pos.nIndex >= nPosNum / 2;   // 20261007 ZJH 这个位置拍目标
            // 20261007 ZJH P2-4a 评审 M1：要核的定位节点带上它是哪一侧（候补开关与有效位按侧取，同装配期）
            QVector<std::pair<QString, bool>> vecNodes;   // 20261007 ZJH （节点名, 是对象侧）
            if (bObjectSide && !pos.object.strNode.isEmpty()) vecNodes.push_back({pos.object.strNode, true});    // 20261007 ZJH 对象节点
            if (bTargetSide && !pos.target.strNode.isEmpty()) vecNodes.push_back({pos.target.strNode, false});   // 20261007 ZJH 目标节点
            for (const auto& [strNode, bObjectNode] : vecNodes) {   // 20261007 ZJH 逐个节点
                const vision::FlowNode* pNode = itDef->flow.node(strNode);   // 20261007 ZJH 节点
                if (pNode == nullptr) {   // 20261007 ZJH 没有：跳过
                    continue;   // 20261007 ZJH 防御
                }
                const QVariantMap mParams = pNode->params.toMap();          // 20261007 ZJH 节点参数（含品种模板）
                for (int p = 0; p < data.products.vecProducts.size(); ++p) {   // 20261007 ZJH 逐个品种
                    const align::AlignProduct& prod = data.products.vecProducts[p];                                  // 20261007 ZJH 这个品种
                    const int nNeed = align::alignAuxMaskAt(ws.layout(), prod.solve, pos.nIndex);   // 20261007 ZJH 与引擎拍照时的 nAuxMask 同一函数
                    // 20261007 ZJH 这个品种在这个位置不要辅助点：不核
                    if (nNeed == 0) {
                        continue;   // 20261007 ZJH 不核
                    }
                    const int nCandMask = align::alignCandidateTryMask(bObjectNode ? prod.object : prod.target);   // 20261007 ZJH 评审 M1：该侧引擎可能试到的候补
                    int nCap = 0;      // 20261007 ZJH 能出的
                    QString strDesc;   // 20261007 ZJH 各模板的工具类型
                    // 20261007 ZJH 这个品种在这个节点没有模板 / 一个能成功的模板都没有：不知道（拍照时报未训练，上面已有提示）
                    if (!bv::auxCapabilityOfNodeParams(mParams, p, nCandMask, &nCap, &strDesc)) {
                        continue;   // 20261007 ZJH 不知道：不告警
                    }
                    // 20261007 ZJH 出得了：不告警
                    if ((nNeed & ~nCap) == 0) {
                        continue;   // 20261007 ZJH 不告警
                    }
                    const QString strCap = nCap == 0 ? QCoreApplication::translate("quartz::app::AlignImport", "无辅助点") : align::alignAuxMaskText(nCap);   // 20261007 ZJH 能出的（文字）
                    const QString strKey = QStringLiteral("%1|%2|%3|%4|%5").arg(pos.nIndex + 1).arg(strNode, align::alignAuxMaskText(nNeed), strCap, strDesc);   // 20261007 ZJH 一句话的要素
                    mapAuxWarn[strKey] << QString::number(p + 1);   // 20261007 ZJH 收品种
                }
            }
        }
        // 20261007 ZJH 逐句告警（品种并起来）
        for (auto it = mapAuxWarn.cbegin(); it != mapAuxWarn.cend(); ++it) {
            const QStringList lstPart = it.key().split(QLatin1Char('|'));   // 20261007 ZJH 位置、节点、要的、能出的、说明
            fnWarn(ws.strName, QCoreApplication::translate("quartz::app::AlignImport", "品种 %1 的对位方式在位置 %2 要辅助点 %3（辅助点重构 / 辅助边 / 权重圆心），"   // 20261007 ZJH 一句告警
                                                                                    "「%4」的模板（%5）只出 %6：对位装配会点名拒绝，改求解方式或换成出得了这些辅助点的定位工具（102 / 103 / 105 / 302）")
                                   .arg(it.value().join(QStringLiteral(", ")), lstPart.value(0), lstPart.value(2), lstPart.value(1), lstPart.value(4), lstPart.value(3)));
        }
        // 20261031 ZJH 报告：这个工位生成了几个位置工位、装了哪些品种的模板
        out.report.add(align::BvImportItemKind::Imported, ws.strName,
                       QCoreApplication::translate("quartz::app::AlignImport", "生成位置工位 %1 个（装了品种 %2 的模板，画布上的顶层模板取品种 %3）；模板由 Model.bmp 在 HALCON 重训（Model.pts / Model.ptq 不导入），"
                                                                            "某个品种第一次被用到时才在节点里训练")
                           .arg(ws.vecPositions.size()).arg(fnProductList(lstTplProducts))
                           .arg(nSource >= 0 ? QString::number(nSource + 1) : QCoreApplication::translate("quartz::app::AlignImport", "无")));
    }
    // ------------------------------------------------------------------ ⑤ 在副本上组新方案并自检
    align::AlignConfig cfgOld;   // 20261006 ZJH 旧的 align 段（找上次导入生成、这次不再用的位置工位与通道）
    {
        QString strOldErr;   // 20261006 ZJH 旧段读不进来就当没有（照样能导入，只是旧工位不清）
        if (!align::AlignConfig::fromJson(next.align, &cfgOld, &strOldErr)) {  // 20261031 ZJH 旧段读不进来
            cfgOld = align::AlignConfig();  // 20261031 ZJH 当作没有旧段
        }
    }
    // 20261006 ZJH 上次导入生成的位置工位这次不再生成：删掉（位置工位只归对位用，R-019；留着就是一个没人触发的软触发工位）。
    // 评审 M2：只删带 bvGenerated 标记的——旧 align 段也可能引用用户自建的工位（在结构页手工映射的），那不是导入的东西，不能替人删
    QSet<QString> setOldStations;   // 20261006 ZJH 旧 align 段引用过的工位
    QSet<QString> setOldChannels;   // 20261006 ZJH 旧 PLC 通道
    // 20261031 ZJH 收集旧 align 段引用过的工位与通道
    for (const align::AlignWorkstationConfig& ws : cfgOld.vecWorkstations) {
        setOldChannels.insert(ws.comm.strChannel);   // 20261006 ZJH 通道
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {             // 20261031 ZJH 逐个位置
            if (!pos.strStation.isEmpty()) setOldStations.insert(pos.strStation);   // 20261006 ZJH 工位
        }
    }
    QVector<vision::StationDef> vecStations;   // 20261006 ZJH 新的工位表
    // 20261031 ZJH 逐个现有工位决定留不留
    for (const vision::StationDef& st : next.stations) {
        const bool bGenerated = st.extra.value(QLatin1String(kAlignImportGeneratedKey)).toBool();   // 20261006 ZJH 是不是导入生成的
        // 20261006 ZJH 同名：换成生成的（记一条；不是导入生成的说得更重——原来的流程不保留）
        if (setNewStations.contains(st.strName)) {
            // 20261031 ZJH 告警：同名工位整个被换掉
            fnWarn(st.strName, bGenerated ? QCoreApplication::translate("quartz::app::AlignImport", "方案里已有同名工位（上一次导入生成的），整个换成这次生成的位置工位")
                                          : QCoreApplication::translate("quartz::app::AlignImport", "方案里已有同名工位，但不是导入生成的：整个换成导入生成的位置工位，原来的流程不保留"));
            continue;
        }
        // 20261006 ZJH 旧 align 段引用过、这次不生成
        if (setOldStations.contains(st.strName)) {
            // 20261006 ZJH 导入生成的：删
            if (bGenerated) {
                // 20261031 ZJH 告警：上次生成的位置工位删掉
                fnWarn(st.strName, QCoreApplication::translate("quartz::app::AlignImport", "上一次导入生成的位置工位这次不再用，从方案里删掉"));
                continue;
            }
            // 20261006 ZJH 不是导入生成的（用户自建，或加标记之前的版本导入的）：保留、点名，删不删由人定
            fnWarn(st.strName, QCoreApplication::translate("quartz::app::AlignImport", "上一次对位配置引用过这个工位，但它不是导入生成的：保留在方案里（对位不再用它），"
                                                                               "不要了请在编辑器里删"));
        }
        vecStations.push_back(st);   // 20261006 ZJH 别的工位原样
    }
    vecStations += vecNewStations;   // 20261006 ZJH 生成的接在后面
    next.stations = vecStations;     // 20261006 ZJH 换上
    // 20261006 ZJH 相机：新建的条目进 cameras 段（指定的相机不动）
    for (auto it = mapNewCameras.cbegin(); it != mapNewCameras.cend(); ++it) {
        next.cameras.insert(it.key(), it.value());  // 20261031 ZJH 新建的相机条目写进方案
    }
    // 20261006 ZJH comm 段：同名通道换成导入的；上次对位用过、这次不再用、名字是导入器前缀的通道删掉（留着会一直去连 PLC）
    {
        const QSet<QString> setNewChannels = channelNamesOf(res.comm);   // 20261006 ZJH 导入的通道
        const QString strPrefixCh = align::BvImportOptions().strChannelPrefix;   // 20261006 ZJH 导入器起名的前缀
        QJsonArray arrChannels;   // 20261006 ZJH 新的通道表
        // 20261031 ZJH 逐条现有通道决定留不留
        for (const QJsonValue& v : next.comm.value(QStringLiteral("channels")).toArray()) {
            const QString strName = v.toObject().value(QStringLiteral("name")).toString();   // 20261006 ZJH 名字
            // 20261006 ZJH 同名：换
            if (setNewChannels.contains(strName)) {
                continue;
            }
            // 20261006 ZJH 旧对位通道、这次不用：删并提示
            if (setOldChannels.contains(strName) && strName.startsWith(strPrefixCh)) {
                // 20261031 ZJH 告警：不再用的旧对位通道删掉
                fnWarn(strName, QCoreApplication::translate("quartz::app::AlignImport", "上一次对位配置的 PLC 通道这次不再用，从方案里删掉"));
                continue;
            }
            arrChannels.append(v);   // 20261006 ZJH 别的通道原样
        }
        for (const QJsonValue& v : res.comm.value(QStringLiteral("channels")).toArray()) {  // 20261031 ZJH 逐条导入的通道
            arrChannels.append(v);   // 20261006 ZJH 导入的通道
        }
        next.comm.insert(QStringLiteral("channels"), arrChannels);   // 20261006 ZJH 换上（comm 段别的键原样）
    }
    next.align = res.config.toJson();   // 20261006 ZJH align 段（位置映射已写回）
    // 20261006 ZJH 自检 1：align 段读得回来
    align::AlignConfig cfgNew;   // 20261006 ZJH 读回
    if (!align::AlignConfig::fromJson(next.align, &cfgNew, &strErr)) {  // 20261031 ZJH 读不回来
        // 20261031 ZJH 交出原因
        return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "生成的 align 段读不回来：%1").arg(strErr));
    }
    // 20261006 ZJH 自检 2：生成的流程合法（类型都已登记、无环）
    for (const vision::StationDef& st : vecNewStations) {
        if (!vision::Flow::validate(st.flow, &registry, &strErr)) {  // 20261031 ZJH 流程不合法
            // 20261031 ZJH 交出原因：点名工位
            return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "生成的位置工位 %1 流程不合法：%2").arg(st.strName, strErr));
        }
    }
    // 20261006 ZJH 自检 3：位置引用的工位 / 节点在方案里、通道在 comm 段里
    {
        QHash<QString, QSet<QString>> mapStationNodes;   // 20261006 ZJH 工位 → 节点名
        for (const vision::StationDef& st : next.stations) {         // 20261031 ZJH 逐个工位
            QSet<QString>& setNodes = mapStationNodes[st.strName];   // 20261006 ZJH 这个工位
            for (const vision::FlowNode& n : st.flow.nodes) setNodes.insert(n.strName);  // 20261031 ZJH 收它的节点名
        }
        if (!cfgNew.checkReferences(mapStationNodes, channelNamesOf(next.comm), &strErr)) {  // 20261031 ZJH 引用检查不过
            return fnFail(strErr);   // 20261006 ZJH 已点名
        }
    }
    // 20261006 ZJH 自检 4：位置工位的相机不喂给非位置工位（R-019 补，装配期同一条规则，导入时先拦）
    for (const vision::StationDef& st : next.stations) {
        // 20261006 ZJH 位置工位自己不查
        if (setNewStations.contains(st.strName)) {
            continue;
        }
        for (const vision::StationDef& pos : vecNewStations) {  // 20261031 ZJH 逐个生成的位置工位
            for (const QString& strCam : pos.lstCameras) {      // 20261031 ZJH 它的每台相机
                if (st.lstCameras.contains(strCam)) {           // 20261031 ZJH 别的工位也用这台相机
                    // 20261031 ZJH 交出原因：点名相机与两个工位
                    return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "相机 %1 既给位置工位 %2 又给工位 %3：对位位置工位的相机只能给位置工位用，先在设备窗口改绑或用相机映射另指一台")
                                      .arg(strCam, pos.strName, st.strName));
                }
            }
        }
    }
    // 20261006 ZJH 自检 5：整份方案往返（工位 JSON、相机段都读得回来）
    {
        vision::Solution probe;   // 20261006 ZJH 读回用
        if (!probe.fromJson(next.toJson(), &strErr)) {  // 20261031 ZJH 往返读不回来
            // 20261031 ZJH 交出原因
            return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "生成的方案读不回来：%1").arg(strErr));
        }
    }
    // 20261006 ZJH 自检 6（评审 m8）：正式位置上已有同名资产——名字里带内容摘要，内容相同就直接用（不搬）；不同 = 被人改过，
    // 不覆盖（覆盖了，引用它的旧方案就静默换了模板图），整次失败、什么都还没碰
    for (AssetMove& mv : vecMoves) {
        // 20261006 ZJH 还没有：照常搬
        if (!QFileInfo::exists(mv.strFinal)) {
            continue;
        }
        QHash<QString, QByteArray> mapFresh;   // 20261006 ZJH 不用前面的缓存：现读现算
        // 20261006 ZJH 内容不符：失败
        if (fileDigest(mv.strFinal, &mapFresh) != mv.baDigest) {
            // 20261031 ZJH 交出原因：点名内容不符的资产
            return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "资产 %1 已存在，内容却与文件名里的摘要不符（被手工改过？）：不覆盖。先把它移走再导入")
                              .arg(QDir::toNativeSeparators(mv.strFinal)));
        }
        mv.bReuse = true;   // 20261006 ZJH 内容相同：直接用
    }
    // ------------------------------------------------------------------ ⑥ 落盘：清残留旁路 → 停引擎 → 资产进位 → 运行数据 commit
    // 20261006 ZJH 评审 m8：上一次导入崩在半路留下的旁路目录（进程没了，DirGuard 没来得及删）——从来没人引用它们，清掉。
    // 不钻链接 / 联接点（不是本次建的，不能假定里面干净）；删不掉只说一声
    {
        const QDir dirPrefix(strRecipes + QLatin1Char('/') + strPrefix);   // 20261006 ZJH 资产前缀目录
        const QStringList lstStale = dirPrefix.entryList({QStringLiteral(".bvimport-assets-*")}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);   // 20261006 ZJH 旁路目录
        for (const QString& strName : lstStale) {  // 20261031 ZJH 逐个残留旁路目录
            const QString strPath = dirPrefix.absoluteFilePath(strName);   // 20261006 ZJH 绝对路径
            // 20261006 ZJH 本次的旁路：不删（守卫最后删）
            if (QDir::cleanPath(strPath) == QDir::cleanPath(strStaging)) {
                continue;
            }
            // 20261006 ZJH 删不掉：说一声（不影响这次导入）
            if (!foundation::removeTreeNoFollow(strPath)) {   // 20261031 ZJH 审核 P3e：调底座那份（不钻链接 / 联接点）
                // 20261031 ZJH 删不掉只记一条告警
                out.lstWarnings << QCoreApplication::translate("quartz::app::AlignImport", "上一次导入留下的旁路目录删不掉：%1").arg(QDir::toNativeSeparators(strPath));
            }
        }
    }
    const bool bWasRunning = pAlign != nullptr && pAlign->isRunning();   // 20261006 ZJH 引擎原来在跑（失败时按原样起回来）
    // 20261006 ZJH commit 前必须停掉使用这些目录的引擎（BvConfigImporter 的约定）。评审 m1：走拆工位同款收尾（暂停接收 → 关位置端口 →
    // 共同截止内等在途指令把失败回给 PLC → 停引擎写挂起 2 → 解绑 PLC 适配器），与 AlignWiring::rebuild 同法——
    // 原来 stop(false) 是急停语义（停机中不回复），在途指令的 PLC 只能干等自己的超时。失败时 start() 会重新绑上、开门
    if (bWasRunning) {
        pAlign->beforeTeardown();  // 20261031 ZJH 拆工位同款收尾
    }
    // 20261006 ZJH 失败时把引擎按原样起回来（起不来写进摘要）
    const auto fnRestart = [&]() -> QString {
        if (!bWasRunning) {     // 20261031 ZJH 原来没在跑
            return QString();   // 20261006 ZJH 原来就没跑
        }
        QString strStartErr;   // 20261006 ZJH 原因
        // 20261031 ZJH 起回来，失败时交出括号里的说明
        return pAlign->start(&strStartErr) ? QString() : QCoreApplication::translate("quartz::app::AlignImport", "（对位引擎没能按原样起回来：%1）").arg(strStartErr);
    };
    QStringList lstRollbackWarn;   // 20261006 ZJH 回滚不完整的说明
    // 20261031 ZJH 逐个待搬资产从旁路改名到正式位置
    for (AssetMove& mv : vecMoves) {
        // 20261006 ZJH 正式位置已有内容相同的：不搬
        if (mv.bReuse) {
            continue;
        }
        bool bStep = mkpathTracked(QFileInfo(mv.strFinal).absolutePath(), &guardCreated.lstDirs);   // 20261006 ZJH 正式目录（建出来的记下，失败时守卫删空目录）
        // 20261006 ZJH 旁路 → 正式（资产按内容命名，正式位置此刻没有这个文件：自检 6 核过）
        if (bStep) {
            bStep = QFile::rename(mv.strStaged, mv.strFinal);  // 20261031 ZJH 旁路文件改名到正式位置
            mv.bMoved = bStep;   // 20261006 ZJH 记下
        }
        // 20261006 ZJH 任一步失败：已搬的全部退回，引擎按原样起回来
        if (!bStep) {
            rollbackAssets(&vecMoves, &lstRollbackWarn);  // 20261031 ZJH 已搬的全部退回
            const QString strRestart = fnRestart();   // 20261006 ZJH 起回引擎
            out.lstWarnings += lstRollbackWarn;      // 20261006 ZJH 回滚不完整的说明
            // 20261031 ZJH 交出原因：点名放不进去的资产
            return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "资产放不到 %1（文件被占用或没有写权限），已退回%2").arg(QDir::toNativeSeparators(mv.strFinal), strRestart));
        }
    }
    align::BvCommitOutcome co;   // 20261006 ZJH 落盘结果
    // 20261006 ZJH 运行数据落盘（自带整批回滚）；失败：资产退回、引擎起回来
    if (!align::BvConfigImporter::commit(res, strRecipes, &strErr, &co)) {
        rollbackAssets(&vecMoves, &lstRollbackWarn);  // 20261031 ZJH 已搬的资产退回
        const QString strRestart = fnRestart();   // 20261006 ZJH 起回引擎
        out.lstWarnings += lstRollbackWarn;      // 20261006 ZJH 回滚不完整的说明
        // 20261031 ZJH 交出原因：落盘失败与起回引擎的结果
        return fnFail(QCoreApplication::translate("quartz::app::AlignImport", "运行数据落盘失败：%1%2").arg(strErr, strRestart));
    }
    // ------------------------------------------------------------------ ⑦ 生效：换方案的四段、重新加载运行数据
    // 20261006 ZJH 资产从不覆盖，没有备份要删；被这次导入替换掉的旧资产（内容变了的）留在原地、没人引用——不删：
    // 旧的资产前缀「assets」由几份老方案共用，这里看不全谁还引用着它
    pSolution->stations = next.stations;   // 20261006 ZJH 工位
    pSolution->cameras = next.cameras;     // 20261006 ZJH 相机
    pSolution->comm = next.comm;           // 20261006 ZJH 通信
    pSolution->align = next.align;         // 20261006 ZJH 对位
    pSolution->markDirty();                // 20261006 ZJH 置脏：调用方接着立即存盘（AlignWiring 的存盘钩子），关窗时的「脏则存」兜底
    // 20261006 ZJH 评审 m7：审计由界面模型（AlignPageModel::runImport）记一条，带上目录、BV 工位、位置工位数与模板份数——组合根不重复记
    // 20261006 ZJH 各工位运行数据重新 load（旧实例的快照已过期；load 失败说一声——磁盘上的数据是对的，重装时会再 load）
    if (pAlign != nullptr) {
        // 20261031 ZJH 逐个导入的 BV 工位重新加载运行数据
        for (const align::AlignWorkstationConfig& ws : res.config.vecWorkstations) {
            align::AlignDataStore* pStore = pAlign->store(ws.strName);   // 20261006 ZJH 现有的运行数据（新工位没有）
            if (pStore == nullptr) {   // 20261031 ZJH 新工位没有现成的运行数据
                continue;
            }
            QStringList lstLoadWarn;   // 20261006 ZJH load 的告警
            if (!pStore->load(&strErr, &lstLoadWarn)) {  // 20261031 ZJH 重新加载失败
                // 20261031 ZJH 记一条告警，盘上数据是对的
                out.lstWarnings << QCoreApplication::translate("quartz::app::AlignImport", "工位 %1 的运行数据重新加载失败：%2").arg(ws.strName, strErr);
            }
            out.lstWarnings += lstLoadWarn;   // 20261006 ZJH 告警照收
        }
    }
    out.bOk = true;   // 20261006 ZJH 成功
    for (const align::AlignWorkstationConfig& ws : res.config.vecWorkstations) {  // 20261031 ZJH 逐个 BV 工位记名字
        out.lstWorkstations << ws.strName;   // 20261006 ZJH 导入的 BV 工位
    }
    for (const vision::StationDef& st : vecNewStations) {  // 20261031 ZJH 逐个生成的位置工位记名字
        out.lstStations << st.strName;   // 20261006 ZJH 生成的位置工位
    }
    out.nTemplates = nTemplates;                // 20261006 ZJH 评审 m7：装进节点的模板份数（界面模型记审计时带上）
    out.lstReplaced = co.lstReplaced;           // 20261006 ZJH 被替换的工位数据
    out.lstCreated = co.lstCreated;             // 20261006 ZJH 新建的工位数据
    out.strBackupDir = co.strBackupDir;         // 20261006 ZJH 旧数据备份
    out.lstWarnings += co.lstWarnings;          // 20261006 ZJH 落盘告警
    // 20261031 ZJH 留痕：来源目录、位置工位数、模板份数与告警数
    QZ_LOGI(kLogTag, QStringLiteral("BV 导入完成：%1，位置工位 %2 个、模板 %3 份、告警 %4 条")
                         .arg(res.strSourceDir).arg(vecNewStations.size()).arg(nTemplates).arg(out.lstWarnings.size()));
    // 20261006 ZJH 调用方要结果才写
    if (pOut != nullptr) {
        *pOut = out;  // 20261031 ZJH 交出结果
    }
    return true;   // 20261006 ZJH 成功
}

}  // namespace quartz::app
