// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：导入品种级数据（07 §6）——Jobs/Jobs.xml（品种总表）、Jobs/NNN/Job.xml
// （CAlignerParam）、Camera.xml（品种级曝光增益）、SearchData.xml（上次搜索结果），模板目录记录，并按 BV 启动规则补齐品种数。
// Job.xml 的读取在 BV 里是严格的（377 处 goto LoadFailed，VBA:20969-25515）：这里对 P1 用到的键逐个按 BV 的必需 / 可选 / 假缺省复现；
// P2+ 的段只查「必需段在不在」（缺了 BV 整份失败），内部键原样保留不逐个查（P2 期接手时补全）。
#include "BvImportInternal.h"
#include "AlignOffset.h"        // 20261006 ZJH P2-2a validateOffsetCoordConfig：对角补偿只在 2v2 有定义
#include "AlignVirtual.h"       // 20261006 ZJH P2-3 virtualObjectAxisDeg：虚拟对象支持的位置数组合
#include "BvParamDecode.h"      // 20261006 ZJH P2-2a kBvMultiTargetMax：多目标槽数 8
#include <QCoreApplication>     // QCoreApplication::translate：报错与报告在产生处翻译
#include <QDir>                 // 模板目录枚举
#include <QFileInfo>            // 文件是否存在
#include <QJsonArray>           // 模板记录数组
#include <QRegularExpression>   // 模板子目录名 Pos<k>_M<j>
#include <algorithm>            // std::max；20261029 ZJH std::clamp：修正 LastChdIndex
#include <climits>              // INT_MIN / INT_MAX

namespace quartz::align::bvimport {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kMaxDelayMs = 600000;            // 20261005 ZJH 延时上限（ms，与 align 数据同口径）
constexpr double kMaxThreshold = 1.0e9;        // 20261005 ZJH 阈值 / 精度上限（与 align 数据同口径）
constexpr int kMaxCheckExtension = 3;          // 20261005 ZJH 检查组的扩展数上限（1 + 3 组）
constexpr int kMaxCameraIndex = 9;             // 20261005 ZJH 相机号上限（相机数 1..10）

// 20261005 ZJH 品种总表（Jobs.xml）读到的东西
struct JobTableInfo {
    int nCount = 0;                           // 20261005 ZJH JobNum
    int nCurrent = 0;                         // 20261005 ZJH CurIndex（0 起）
    QStringList lstNames;                     // 20261005 ZJH 每个品种的名字（下标 = 品种号；ChdJobName）
    QStringList lstFamilyNames;               // 20261005 ZJH 每个品种所属大品种名（单层模式下与品种名不同时进品种 extra）
    QVector<AlignProductFamily> vecFamilies;  // 20261005 ZJH 大品种（只在大小品种模式下进品种表）
};

// 20261005 ZJH 一组补偿 {X, Y, D}（全部必需，VBA:21189-21245 等）
bool readOffsetEntry(BvXmlIn& parent, const QString& strKey, OffsetEntry* pOut, QJsonObject* pExtra, QString* pErr) {
    BvXmlIn in(nullptr, parent.file(), QString(), parent.report());                     // 20261005 ZJH 子读取器（下面赋值）
    if (!parent.subRequired(strKey, &in, pErr)) return false;                           // 20261005 ZJH 段必需
    OffsetEntry e = *pOut;                                                              // 20261005 ZJH 从缺省起
    if (!in.readDouble(QStringLiteral("X"), BvKeyRule::Required, &e.dX, pErr)) return false;   // 20261005 ZJH X（mm）
    if (!in.readDouble(QStringLiteral("Y"), BvKeyRule::Required, &e.dY, pErr)) return false;   // 20261005 ZJH Y（mm）
    if (!in.readDouble(QStringLiteral("D"), BvKeyRule::Required, &e.dD, pErr)) return false;   // 20261005 ZJH D（度）
    if (pExtra != nullptr) {                                                            // 20261005 ZJH 调用方要剩下的
        BvXmlIn::keepRest(pExtra, strKey, in);                                          // 20261005 ZJH 原样（如 Tip 以外的未知键）
    }
    *pOut = e;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 一个检查组 CheckInfo_<e>（VBA:21372-21716；NewTargetDis / NewObjectDis 是假缺省 0.00）
bool readCheckInfo(BvXmlIn& in, AlignCheckInfo* pOut, QString* pErr) {
    AlignCheckInfo c;   // 20261005 ZJH 从结构缺省起
    if (!in.readBool(QStringLiteral("CheckTargetAndObjectDis"), BvKeyRule::Required, &c.bCheckDistanceValid, pErr)) return false;   // 20261005 ZJH 搜索距离有效
    if (!in.readInt(QStringLiteral("CheckMode"), BvKeyRule::Required, 0, 1, &c.nCheckMode, pErr)) return false;                     // 20261005 ZJH 0 输入 / 1 检查
    if (!in.readBool(QStringLiteral("CheckTargetDis"), BvKeyRule::Required, &c.bCheckTargetDis, pErr)) return false;                // 20261005 ZJH 目标距离检查
    if (!in.readDouble(QStringLiteral("TargetDisThreshold"), BvKeyRule::Required, 0.0, kMaxThreshold, &c.dTargetDisThreshold, pErr)) return false;   // 20261005 ZJH 阈值
    for (int i = 0; i < kAlignCheckValueCount; ++i) {   // 20261005 ZJH 标准尺寸 6 个（必需），边界 = 6
        // 20261031 ZJH 第 i 个目标标准尺寸，缺了报错
        if (!in.readDouble(QStringLiteral("TargetDis%1").arg(i), BvKeyRule::Required, &c.arrTargetDis[static_cast<std::size_t>(i)], pErr)) return false;
    }
    for (int i = 0; i < kAlignCheckValueCount; ++i) {   // 20261005 ZJH 实测尺寸 6 个（假缺省 0.00，VBA:21451-21497）
        c.arrNewTargetDis[static_cast<std::size_t>(i)] = 0.0;   // 20261005 ZJH BV 先赋的缺省
        // 20261031 ZJH 第 i 个目标实测尺寸，缺了按假缺省记报告
        if (!in.readDouble(QStringLiteral("NewTargetDis%1").arg(i), BvKeyRule::FakeDefault, &c.arrNewTargetDis[static_cast<std::size_t>(i)], pErr)) return false;
    }
    if (!in.readBool(QStringLiteral("CheckObjectDis"), BvKeyRule::Required, &c.bCheckObjectDis, pErr)) return false;                // 20261005 ZJH 对象距离检查
    if (!in.readDouble(QStringLiteral("ObjectDisThreshold"), BvKeyRule::Required, 0.0, kMaxThreshold, &c.dObjectDisThreshold, pErr)) return false;   // 20261005 ZJH 阈值
    for (int i = 0; i < kAlignCheckValueCount; ++i) {   // 20261005 ZJH 对象标准尺寸（必需）
        // 20261031 ZJH 第 i 个对象标准尺寸，缺了报错
        if (!in.readDouble(QStringLiteral("ObjectDis%1").arg(i), BvKeyRule::Required, &c.arrObjectDis[static_cast<std::size_t>(i)], pErr)) return false;
    }
    for (int i = 0; i < kAlignCheckValueCount; ++i) {   // 20261005 ZJH 对象实测尺寸（假缺省 0.00，VBA:21559-21605）
        c.arrNewObjectDis[static_cast<std::size_t>(i)] = 0.0;   // 20261005 ZJH BV 先赋的缺省
        // 20261031 ZJH 第 i 个对象实测尺寸，缺了按假缺省记报告
        if (!in.readDouble(QStringLiteral("NewObjectDis%1").arg(i), BvKeyRule::FakeDefault, &c.arrNewObjectDis[static_cast<std::size_t>(i)], pErr)) return false;
    }
    if (!in.readBool(QStringLiteral("CheckTargetAngle"), BvKeyRule::Required, &c.bCheckTargetAngle, pErr)) return false;            // 20261005 ZJH 目标角度检查
    if (!in.readDouble(QStringLiteral("TargetAngleThreshold"), BvKeyRule::Required, 0.0, kMaxThreshold, &c.dTargetAngleThreshold, pErr)) return false;   // 20261005 ZJH 阈值
    for (int i = 0; i < kAlignCheckValueCount; ++i) {   // 20261005 ZJH 目标标准角度（必需）
        // 20261031 ZJH 第 i 个目标标准角度，缺了报错
        if (!in.readDouble(QStringLiteral("TargetAngle%1").arg(i), BvKeyRule::Required, &c.arrTargetAngle[static_cast<std::size_t>(i)], pErr)) return false;
    }
    if (!in.readBool(QStringLiteral("CheckObjectAngle"), BvKeyRule::Required, &c.bCheckObjectAngle, pErr)) return false;            // 20261005 ZJH 对象角度检查
    if (!in.readDouble(QStringLiteral("ObjectAngleThreshold"), BvKeyRule::Required, 0.0, kMaxThreshold, &c.dObjectAngleThreshold, pErr)) return false;   // 20261005 ZJH 阈值
    for (int i = 0; i < kAlignCheckValueCount; ++i) {   // 20261005 ZJH 对象标准角度（必需）
        // 20261031 ZJH 第 i 个对象标准角度，缺了报错
        if (!in.readDouble(QStringLiteral("ObjectAngle%1").arg(i), BvKeyRule::Required, &c.arrObjectAngle[static_cast<std::size_t>(i)], pErr)) return false;
    }
    c.extra = in.rest();   // 20261005 ZJH 未知键原样
    *pOut = c;             // 20261005 ZJH 输出
    return true;           // 20261005 ZJH 成功
}

// 20261005 ZJH 一侧（Target / Object）的模板设置：位置个数、候补开关与有效位（必需，VBA:23529-23682）、模板级曝光（可选段，段在则每格必需）
bool readTemplateSide(BvXmlIn& in, const QString& strSide, int nPosNum, AlignTemplateSet* pOut, QJsonObject* pExtra, QString* pErr) {
    AlignTemplateSet t = *pOut;   // 20261005 ZJH 从调用方的缺省起（模板位置数 = 位置数、曝光按位置数建满）
    if (!in.readInt(strSide + QStringLiteral("PatNum"), BvKeyRule::Required, 0, kAlignMaxPositionNum, &t.nPatNum, pErr)) return false;   // 20261005 ZJH 模板位置个数
    if (!in.readBool(strSide + QStringLiteral("CandidateEnable"), BvKeyRule::Required, &t.bCandidateEnable, pErr)) return false;          // 20261005 ZJH 候补开关
    if (!in.readBool(strSide + QStringLiteral("CandidateSync"), BvKeyRule::Required, &t.bCandidateSync, pErr)) return false;              // 20261005 ZJH 成对搜索
    for (int j = 0; j < kAlignTemplateSlotCount; ++j) {                                                    // 20261005 ZJH 候补有效位 0..4（必需），边界 = 5 槽
        const QString strKey = strSide + QStringLiteral("CandidateOffset%1").arg(j);              // 20261005 ZJH 段名
        BvXmlIn inC(nullptr, in.file(), QString(), in.report());                                  // 20261005 ZJH 子读取器
        if (!in.subRequired(strKey, &inC, pErr)) return false;                                    // 20261005 ZJH 段必需
        bool bValid = false;                                                                      // 20261005 ZJH 有效位
        if (!inC.readBool(QStringLiteral("Enable"), BvKeyRule::Required, &bValid, pErr)) return false;   // 20261005 ZJH Enable 必需
        t.arrCandidateValid[static_cast<std::size_t>(j)] = bValid;                                // 20261005 ZJH 写入
        BvXmlIn::keepRest(pExtra, strKey, inC);                                                   // 20261005 ZJH 已注释掉的 X/Y/D 等原样
    }
    bool bShutter = false;                                                                        // 20261005 ZJH 模板级曝光段在不在
    BvXmlIn inS = in.sub(QStringLiteral("All%1SearchShutter").arg(strSide), &bShutter);           // 20261005 ZJH All{Target,Object}SearchShutter
    if (bShutter) {                                                                               // 20261005 ZJH 段在：每个位置 × 5 个槽都必需（VBA:23859）
        t.vecShutters.clear();                                                                    // 20261005 ZJH 按文件重建
        for (int k = 0; k < nPosNum; ++k) {                                                       // 20261005 ZJH 逐位置，边界 = 位置数（BV GetPosNum）
            std::array<AlignSearchShutter, kAlignTemplateSlotCount> arrSlots{};                   // 20261005 ZJH 这一位置的 5 个槽
            for (int j = 0; j < kAlignTemplateSlotCount; ++j) {                                            // 20261005 ZJH 逐槽
                BvXmlIn inSlot(nullptr, in.file(), QString(), in.report());                       // 20261005 ZJH 槽读取器
                if (!inS.subRequired(QStringLiteral("PatIndex%1_CandIndex%2").arg(k).arg(j), &inSlot, pErr)) return false;   // 20261005 ZJH 必需
                AlignSearchShutter& s = arrSlots[static_cast<std::size_t>(j)];                    // 20261005 ZJH 简写
                if (!inSlot.readBool(QStringLiteral("bShutterEnable"), BvKeyRule::Quiet, &s.bShutterEnable, pErr)) return false;   // 20261005 ZJH 曝光生效
                if (!inSlot.readBool(QStringLiteral("bGainEnable"), BvKeyRule::Quiet, &s.bGainEnable, pErr)) return false;         // 20261005 ZJH 增益生效
                if (!inSlot.readBool(QStringLiteral("bGammaEnable"), BvKeyRule::Quiet, &s.bGammaEnable, pErr)) return false;       // 20261005 ZJH Gamma 生效
                if (!inSlot.readDouble(QStringLiteral("dShutter"), BvKeyRule::Quiet, 0.0, 1.0e7, &s.dShutterMs, pErr)) return false;   // 20261005 ZJH 曝光（ms，非负）
                if (!inSlot.readDouble(QStringLiteral("dGain"), BvKeyRule::Quiet, &s.dGain, pErr)) return false;                   // 20261005 ZJH 增益
                if (!inSlot.readDouble(QStringLiteral("dGamma"), BvKeyRule::Quiet, &s.dGamma, pErr)) return false;                 // 20261005 ZJH Gamma
                s.extra = inSlot.rest();                                                          // 20261005 ZJH 未知键原样
            }
            t.vecShutters.push_back(arrSlots);                                                    // 20261005 ZJH 收下这一位置
        }
        BvXmlIn::keepRest(pExtra, QStringLiteral("All%1SearchShutter").arg(strSide), inS);        // 20261005 ZJH 多出来的格原样
    }
    *pOut = t;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 品种级开关表：非 0 即触发
struct ProductSwitch {
    const char* szPath;   // 20261005 ZJH AlignParam 下的键路径（可带「/」）
    const char* szCode;   // 20261005 ZJH 报告标识
    const char* szWhat;   // 20261005 ZJH 说明（QT_TRANSLATE_NOOP）
};

// 20261005 ZJH 品种参数里 P1 不支持、又会改变对位计算的开关（10 章 §1.1 P2/P5/P6）。
// 20261006 ZJH P2-2a：目标固定补偿（FAFO / 应用）、分区域补偿、八字对位已接进引擎，移出本表（对角补偿另按 2v2 判，见 readProduct）
// 20261006 ZJH P2-3：虚拟对象 Mark（VObjectEnable）已接进引擎，移出本表、在 readProduct 里读成有类型字段
const ProductSwitch kUnsupportedProductSwitches[] = {
    {"TargetMultiMarkMode/nMultiMarkMode", "TargetMultiMarkMode", QT_TRANSLATE_NOOP("BvImport", "目标多标记点模式（P3+，未排期）")},   // 20261007 ZJH P2 收口 m2：期次订正
    {"ObjectMultiMarkMode/nMultiMarkMode", "ObjectMultiMarkMode", QT_TRANSLATE_NOOP("BvImport", "对象多标记点模式（P3+，未排期）")},
};
// 20261007 ZJH P2-3 评审 m7：关联标定开关（CalibTargetMarkEnable）移出上表——BV 只在目标对象分离工位读它（见 kSeparateOnlySections），
// 不分离工位开着也不执行，原来一律判不支持是误报。分离工位开着照旧判不支持（P6）
const ProductSwitch kSeparateOnlyUnsupportedSwitch = {"CalibTargetMarkEnable", "CalibTargetMarkEnable", QT_TRANSLATE_NOOP("BvImport", "关联标定（P6）")};

// 20261005 ZJH 受平台级总开关管的品种级开关：平台选项里的总开关也开着，品种标志才在 BV 里生效（才判不支持）；
// 总开关关着时品种标志只是留在文件里的旧值（常见：先开平台选项、在品种里设好，后来又把平台选项关掉），BV 照常按普通品种跑——
// 记「已原样保留、P1 不执行」，不拒绝导入、不给品种打不支持标识。
//   · 在线补偿：BV 读 PLC 改基础补偿前要求「平台选项 EnableOnlineOffset 且 品种 OnlineOffsetInfo/EnableOnlineOffset」
//     同时为真（vsBaseOnlineOffset.cpp:147），否则直接返回、不改任何东西；
//   · 20261006 ZJH P2-3：位置虚拟模式（ProductPositionVirtualInfo）已接进引擎，移出本表、在 readProduct 里读成有类型字段
//     （平台级总开关关着时品种标志不起作用，照导并说明，见 readProduct）
struct GatedProductSwitch {
    const char* szPath;   // 20261005 ZJH AlignParam 下的品种级键路径
    const char* szCode;   // 20261005 ZJH 报告标识
    const char* szGate;   // 20261005 ZJH 平台选项里的总开关键名（原样留在 options.extra 里）
    const char* szWhat;   // 20261005 ZJH 说明（QT_TRANSLATE_NOOP）
};
// 20261031 ZJH 受平台级总开关管的品种开关表
const GatedProductSwitch kGatedProductSwitches[] = {
    // 20261031 ZJH 在线补偿：品种标志与平台选项同时开着才算 BV 真会执行
    {"OnlineOffsetInfo/EnableOnlineOffset", "OnlineOffsetInfo", "EnableOnlineOffset", QT_TRANSLATE_NOOP("BvImport", "AOI 实时在线补偿（会改基础补偿，P5）")},
};

// 20261005 ZJH 平台选项里原样保留的一个开关值（options.extra 里是 BV 原文）：与 BvXmlIn::peekInt 同口径——去首尾空白按十进制整数读，
// 缺失 / 不是整数一律按 0（关）
int platformOptionSwitch(const AlignWorkstationConfig& ws, const char* szKey) {
    bool bOk = false;                                                                                    // 20261005 ZJH 解析成功没有
    const int nValue = ws.options.extra.value(QString::fromLatin1(szKey)).toString().trimmed().toInt(&bOk);   // 20261005 ZJH 原文转整数
    return bOk ? nValue : 0;                                                                             // 20261005 ZJH 返回值或 0
}

// 20261005 ZJH 品种参数里开着也照导、P1 不执行的开关（只影响 P5 工艺指令）
const ProductSwitch kMarkedProductSwitches[] = {
    // 20261031 ZJH 焊接与折弯检测两个开关，开着只标记、原样保留不执行
    {"WeldInfo/EnableWeld", "WeldInfo", QT_TRANSLATE_NOOP("BvImport", "焊接（FWEL / FSOL，P5）")},
    {"BendInfo/AlignBendInfo/EnableBendInspect", "BendInfo", QT_TRANSLATE_NOOP("BvImport", "折弯检测（FBPF / FVAL，P5）")},
};

// 20261005 ZJH AlignParam 下 P2+ 才用、BV 又是必需的段（缺了 BV 整份失败）：只查在不在，内容原样保留。
// 20261006 ZJH P2-2a：PositionModeInfo、ProductSizeInfo、八字三键、AlignOffsetByArea 改为逐键读（readProduct），移出本表
// 20261006 ZJH P2-3：ProductPositionVirtualInfo、VObjectEnable 改为逐键读（readProduct），移出本表
// 20261007 ZJH P2-3 评审 m7：关联模板四键移到 kSeparateOnlySections（不分离工位 BV 不找）
const char* const kRequiredP2Sections[] = {
    // 20261031 ZJH 焊接、折弯两段，检测候补开关、成对开关与 5 个检测候补有效位段
    "WeldInfo", "BendInfo", "InspectCandidateEnable", "InspectCandidateSyncEnable",
    "InspectCandidateOffset0", "InspectCandidateOffset1", "InspectCandidateOffset2", "InspectCandidateOffset3", "InspectCandidateOffset4",
};

// 20261007 ZJH P2-3 评审 m7：关联模板四键——BV 加载品种时只在目标对象分离（m_bTargetObjectCamSeparate）的工位找，缺了 goto LoadFailed
//（vsBaseVisionAlign.cpp:23757-23789）；不分离工位不找、不读（内存里留构造缺省）。只查在不在，内容原样保留
const char* const kSeparateOnlySections[] = {
    // 20261031 ZJH 关联模板的开关、模式与二维码外框两项
    "CalibTargetMarkEnable", "CalibTargetMarkPatternMode", "CalibTargetDMCodeOutLineEnable", "CalibTargetDMCodeOutLinePercent",
};

// 20261005 ZJH 读一个品种的 Job.xml（nIndex：品种下标；strRel：文件相对路径）
bool readProduct(Ctx& ctx, const AlignWorkstationConfig& ws, const QString& strRel, AlignProduct* pOut, QStringList* pUnsupported, QString* pErr) {
    BvXmlNode root;                                                                   // 20261005 ZJH 元素树
    bool bExists = false;                                                             // 20261005 ZJH 在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;         // 20261005 ZJH 坏文件：报错（BV 会让整张品种表失败并静默重建，X-15）
    if (!bExists) {                                                                   // 20261005 ZJH 品种表里列了、文件却没有
        // 20261031 ZJH 报出品种文件缺失，说明 BV 会整表重建
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 不存在（Jobs.xml 列了这个品种；BV 会让整张品种表加载失败并静默重建，X-15），不导入").arg(strRel));
    }
    if (root.strTag != QStringLiteral("JobConfig")) {                                 // 20261005 ZJH 根元素不对
        // 20261031 ZJH 报出根元素名不对
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：根元素是 %2，应为 JobConfig").arg(strRel, root.strTag));
    }
    BvXmlIn inRoot(&root, strRel, QStringLiteral("JobConfig"), ctx.pReport);          // 20261005 ZJH 根读取器
    BvXmlIn in(nullptr, strRel, QString(), ctx.pReport);                              // 20261005 ZJH AlignParam 读取器（下面赋值）
    if (!inRoot.subRequired(QStringLiteral("AlignParam"), &in, pErr)) return false;   // 20261005 ZJH AlignParam 必需
    AlignProduct p = AlignProduct::makeDefault(ws.nPositionNum);                      // 20261005 ZJH 新建品种缺省（模板位置数 = 位置数）
    QJsonObject oBv;                                                                  // 20261005 ZJH AlignParam 里各段剩下的原样内容
    // 20261005 ZJH ---- A 精度与时序（全部必需）----
    if (!in.readInt(QStringLiteral("AlignMaxTime"), BvKeyRule::Required, 0, kAlignMaxAlignTimes, &p.precision.nMaxTimes, pErr)) return false;   // 20261005 ZJH 最多对位次数（0 照导：X-49【兼】）
    int nPrecType = 0;                                                                // 20261005 ZJH 精度口径
    if (!in.readInt(QStringLiteral("AlignerPrecisionType"), BvKeyRule::Required, 0, 1, &nPrecType, pErr)) return false;   // 20261005 ZJH 0 产品 / 1 平台
    p.precision.eType = static_cast<PrecisionType>(nPrecType);                        // 20261005 ZJH 范围已核
    {
        BvXmlIn inPrec(nullptr, strRel, QString(), ctx.pReport);                      // 20261005 ZJH 精度段
        if (!in.subRequired(QStringLiteral("AlignPrecision"), &inPrec, pErr)) return false;   // 20261005 ZJH 必需
        if (!inPrec.readDouble(QStringLiteral("X"), BvKeyRule::Required, 0.0, kMaxThreshold, &p.precision.dX, pErr)) return false;   // 20261005 ZJH X 精度（非负，R-38）
        if (!inPrec.readDouble(QStringLiteral("Y"), BvKeyRule::Required, 0.0, kMaxThreshold, &p.precision.dY, pErr)) return false;   // 20261005 ZJH Y 精度
        if (!inPrec.readDouble(QStringLiteral("D"), BvKeyRule::Required, 0.0, kMaxThreshold, &p.precision.dD, pErr)) return false;   // 20261005 ZJH D 精度
        BvXmlIn::keepRest(&oBv, QStringLiteral("AlignPrecision"), inPrec);            // 20261005 ZJH 未知键原样
    }
    // 20261005 ZJH 三个延时（负数 BV 只在界面钳 0，文件原值照用；A 阶段裁定拒绝）
    if (!in.readInt(QStringLiteral("SearchDelayTime"), BvKeyRule::Required, 0, kMaxDelayMs, &p.nTargetSearchDelayMs, pErr)) return false;        // 20261005 ZJH 目标拍照前
    if (!in.readInt(QStringLiteral("ObjectSearchDelayTime"), BvKeyRule::Required, 0, kMaxDelayMs, &p.nObjectSearchDelayMs, pErr)) return false;  // 20261005 ZJH 对象拍照前
    if (!in.readInt(QStringLiteral("ObjectSearchDelayTime2"), BvKeyRule::Required, 0, kMaxDelayMs, &p.nObjectSearchDelay2Ms, pErr)) return false;   // 20261005 ZJH 对象第二次
    if (!in.readBool(QStringLiteral("EnableObjectSearchDelayTime2"), BvKeyRule::Required, &p.bObjectSearchDelay2Enable, pErr)) return false;    // 20261005 ZJH 第二次延时开关
    // 20261005 ZJH ---- B 补偿 ----
    {
        BvXmlIn inDir(nullptr, strRel, QString(), ctx.pReport);                       // 20261005 ZJH 补偿方向段
        if (!in.subRequired(QStringLiteral("ProductOffsetInfo"), &inDir, pErr)) return false;   // 20261005 ZJH 必需
        if (!inDir.readBool(QStringLiteral("EnableProductOffsetXDirection"), BvKeyRule::Required, &p.offsetFlags.bReverseX, pErr)) return false;   // 20261005 ZJH X 取反
        if (!inDir.readBool(QStringLiteral("EnableProductOffsetYDirection"), BvKeyRule::Required, &p.offsetFlags.bReverseY, pErr)) return false;   // 20261005 ZJH Y 取反
        if (!inDir.readBool(QStringLiteral("EnableProductOffsetDDirection"), BvKeyRule::Required, &p.offsetFlags.bReverseD, pErr)) return false;   // 20261005 ZJH D 取反
        if (!inDir.readBool(QStringLiteral("EnableProductOffsetXSetting"), BvKeyRule::Required, &p.offsetFlags.bSwapXY, pErr)) return false;     // 20261005 ZJH X/Y 对调
        // 20261005 ZJH Y / D Setting：BV 必需、但界面隐藏运行时不用（BAT:29211）；只查在不在，原值留在 extra（A 阶段约定）
        if (!inDir.requirePresent(QStringLiteral("EnableProductOffsetYSetting"), pErr)) return false;
        // 20261031 ZJH D 方向的设置键同样只查在不在
        if (!inDir.requirePresent(QStringLiteral("EnableProductOffsetDSetting"), pErr)) return false;
        BvXmlIn::keepRest(&oBv, QStringLiteral("ProductOffsetInfo"), inDir);          // 20261005 ZJH Y / D Setting 原样
    }
    int nCoord = 0;                                                                   // 20261005 ZJH 补偿坐标系
    if (!in.readInt(QStringLiteral("AlignOffsetCoordType"), BvKeyRule::Required, 0, 4, &nCoord, pErr)) return false;   // 20261005 ZJH 0..4
    p.eOffsetCoord = static_cast<OffsetCoordType>(nCoord);                            // 20261005 ZJH 范围已核
    // 20261006 ZJH P2-2a：对角 Mark 坐标系（3 / 4）已接进引擎，但只在 2v2 有定义——3v3 旋转中心被注释、平移用未初始化变量（X-03），
    // 1v1 / 4v4 / 5v5 两个对角原语什么都不写、按零点求解（D-106）：这些组合照旧报不支持
    if (validateOffsetCoordConfig(p.eOffsetCoord, ws.layout()) != AlignStatus::Ok) {
        // 20261031 ZJH 报告点名补偿坐标系与位置数组合不支持，并记进品种的不支持标识
        flagUnsupported(ctx, in.where(QStringLiteral("AlignOffsetCoordType")), QStringLiteral("AlignOffsetCoordType"),
                        QCoreApplication::translate("BvImport", "补偿坐标系 %1（对角 Mark）只在每侧 2 个点（2v2）时有定义，当前位置数 %2 不支持（X-03 / D-106）")
                            .arg(nCoord).arg(ws.nPositionNum),
                        pUnsupported);
    }
    if (!readOffsetEntry(in, QStringLiteral("AlignBaseOffset"), &p.baseOffset, &oBv, pErr)) return false;   // 20261005 ZJH 基础补偿
    for (int n = 0; n < kOffsetGroupCount; ++n) {                                     // 20261005 ZJH 补偿表 25 组（必需），边界 = 25
        const QString strKey = QStringLiteral("AlignOffset%1").arg(n);                // 20261005 ZJH 段名
        BvXmlIn inOfs(nullptr, strRel, QString(), ctx.pReport);                       // 20261005 ZJH 段读取器
        if (!in.subRequired(strKey, &inOfs, pErr)) return false;                      // 20261005 ZJH 必需
        OffsetEntry& e = p.arrOffset[static_cast<std::size_t>(n)];                    // 20261005 ZJH 简写
        if (!inOfs.readDouble(QStringLiteral("X"), BvKeyRule::Required, &e.dX, pErr)) return false;   // 20261005 ZJH X
        if (!inOfs.readDouble(QStringLiteral("Y"), BvKeyRule::Required, &e.dY, pErr)) return false;   // 20261005 ZJH Y
        if (!inOfs.readDouble(QStringLiteral("D"), BvKeyRule::Required, &e.dD, pErr)) return false;   // 20261005 ZJH D
        QString strTip = QStringLiteral("---");                                       // 20261005 ZJH 假缺省：BV 找不到 Tip 时先赋 "---"（VBA:21254-21258）
        if (!inOfs.readString(QStringLiteral("Tip"), BvKeyRule::FakeDefault, &strTip, pErr)) return false;   // 20261005 ZJH 备注
        p.arrOffsetTip[static_cast<std::size_t>(n)] = strTip;                         // 20261005 ZJH 写入
        BvXmlIn::keepRest(&oBv, strKey, inOfs);                                       // 20261005 ZJH 未知键原样
    }
    if (!in.readBool(QStringLiteral("EnableAlnTargetOffset"), BvKeyRule::Required, &p.bTargetOffsetEnable, pErr)) return false;          // 20261005 ZJH 目标补偿多次对位
    if (!in.readBool(QStringLiteral("EnableAlnSendTargetOffsetToPLC"), BvKeyRule::Required, &p.bTargetOffsetToPlc, pErr)) return false;  // 20261005 ZJH 目标补偿发 PLC
    if (!in.readDouble(QStringLiteral("AlnTargetOffsetX"), BvKeyRule::Required, &p.vTargetOffset.dX, pErr)) return false;               // 20261005 ZJH 目标补偿 X
    if (!in.readDouble(QStringLiteral("AlnTargetOffsetY"), BvKeyRule::Required, &p.vTargetOffset.dY, pErr)) return false;               // 20261005 ZJH 目标补偿 Y
    for (int n = 0; n < kBenchOffsetGroupCount; ++n) {                                // 20261005 ZJH 下料补偿 25 组（必需）
        // 20261031 ZJH 第 n 组下料补偿，读 X、Y、D，未知键并进原样内容
        if (!readOffsetEntry(in, QStringLiteral("AlignBenchOffset%1").arg(n), &p.arrBenchOffset[static_cast<std::size_t>(n)], &oBv, pErr)) return false;
    }
    // 20261005 ZJH ---- C 检查模式（每个扩展序号一组，必需）----
    {
        BvXmlIn inChk(nullptr, strRel, QString(), ctx.pReport);                       // 20261005 ZJH 检查段
        if (!in.subRequired(QStringLiteral("AlignCheckInfo"), &inChk, pErr)) return false;   // 20261005 ZJH 必需
        int nExt = 0;                                                                 // 20261005 ZJH 扩展数
        if (!inChk.readInt(QStringLiteral("MultiCalibExtensionMaxNum"), BvKeyRule::Required, 0, kMaxCheckExtension, &nExt, pErr)) return false;   // 20261005 ZJH 0..3
        p.vecChecks.clear();                                                          // 20261005 ZJH 按文件重建
        for (int e = 0; e <= nExt; ++e) {                                             // 20261005 ZJH 1 + 扩展数 组
            const QString strKey = QStringLiteral("CheckInfo_%1").arg(e);             // 20261005 ZJH 段名
            BvXmlIn inOne(nullptr, strRel, QString(), ctx.pReport);                   // 20261005 ZJH 段读取器
            if (!inChk.subRequired(strKey, &inOne, pErr)) return false;               // 20261005 ZJH 必需
            AlignCheckInfo c;                                                         // 20261005 ZJH 一组
            if (!readCheckInfo(inOne, &c, pErr)) return false;                        // 20261005 ZJH 读
            p.vecChecks.push_back(c);                                                 // 20261005 ZJH 收下
        }
        BvXmlIn::keepRest(&oBv, QStringLiteral("AlignCheckInfo"), inChk);             // 20261005 ZJH 多出来的组原样
    }
    // 20261005 ZJH ---- D 对位模式（全部必需）----
    int nMode = 0;   // 20261005 ZJH 方式值（存枚举值，不是下拉序号）
    if (!in.readInt(QStringLiteral("Aligner2Vs2Type"), BvKeyRule::Required, 0, 8, &nMode, pErr)) return false;    // 20261005 ZJH 2v2 0..8
    p.solve.e2v2 = static_cast<Align2v2Mode>(nMode);                                                              // 20261005 ZJH 范围已核
    nMode = 0;                                                                                                    // 20261005 ZJH 复位
    if (!in.readInt(QStringLiteral("Aligner3Vs3Type"), BvKeyRule::Required, 0, 3, &nMode, pErr)) return false;    // 20261005 ZJH 3v3 0..3
    p.solve.e3v3 = static_cast<Align3v3Mode>(nMode);                                                              // 20261005 ZJH 范围已核
    nMode = 0;                                                                                                    // 20261005 ZJH 复位（缺省值 0）
    if (!in.readInt(QStringLiteral("Aligner4Vs4Type"), BvKeyRule::Required, 0, 12, &nMode, pErr)) return false;   // 20261005 ZJH 4v4 0..12
    p.solve.e4v4 = static_cast<Align4v4Mode>(nMode);                                                              // 20261005 ZJH 范围已核
    nMode = 0;                                                                                                    // 20261005 ZJH 复位（缺省值 0）
    if (!in.readInt(QStringLiteral("Aligner5Vs5Type"), BvKeyRule::Required, 0, 5, &nMode, pErr)) return false;    // 20261005 ZJH 5v5 0..5
    p.solve.e5v5 = static_cast<Align5v5Mode>(nMode);                                                              // 20261005 ZJH 范围已核
    if (!in.readDouble(QStringLiteral("AlignerWeight"), BvKeyRule::Required, 0.0, 1.0, &p.solve.dWeight, pErr)) return false;   // 20261005 ZJH 权重 [0,1]
    if (!in.readInt(QStringLiteral("AlignerCirclePos"), BvKeyRule::Required, 0, kAlignMaxPositionNum - 1, &p.solve.nCirclePos, pErr)) return false;   // 20261005 ZJH 圆孔位置
    nMode = 0;                                                                                                    // 20261005 ZJH 复位（缺省值 0）
    if (!in.readInt(QStringLiteral("AlignerMoveType"), BvKeyRule::Required, 0, 6, &nMode, pErr)) return false;    // 20261005 ZJH 移动类型 0..6
    p.solve.eMove = static_cast<AlignMoveType>(nMode);                                                            // 20261005 ZJH 范围已核
    nMode = 2;                                                                                                    // 20261005 ZJH 垂直模式缺省 2
    if (!in.readInt(QStringLiteral("AlignAngleVecticalMode"), BvKeyRule::Required, 0, 2, &nMode, pErr)) return false;   // 20261005 ZJH 原拼写 Vectical
    p.solve.eVertical = static_cast<VerticalMode>(nMode);                                                         // 20261005 ZJH 范围已核
    // 20261005 ZJH AlignAngleVectical（开关）在 BV 里读写都已注释（Summer0404）：不读，键在就原样留在 extra
    // 20261006 ZJH P2-2a：自选点 AlignPosSet（VBA:21736；段与各键都可选，缺了取结构缺省：启用 0、1，下标 0，Only 为 1——tagAlignPosSet::LoadModelFromFile）
    {
        bool bPosSet = false;                                                          // 20261006 ZJH 段在不在
        BvXmlIn inSet = in.sub(QStringLiteral("AlignPosSet"), &bPosSet);               // 20261006 ZJH 段读取器
        if (bPosSet) {                                                                 // 20261006 ZJH 段在才读
            AlignPosSet& s = p.solve.posSet;                                           // 20261006 ZJH 简写
            // 20261006 ZJH 两张启用表：List_Enable{Object,Target}Pos/Pos0..9（MAXPOSNUM = 10）
            const struct { const char* szList; std::array<bool, kMaxPosNum>* pArr; } aLists[] = {
                // 20261031 ZJH 对象侧启用表与目标侧启用表
                {"List_EnableObjectPos", &s.arrEnableObject}, {"List_EnableTargetPos", &s.arrEnableTarget}};
            for (const auto& li : aLists) {                                            // 20261006 ZJH 逐张表
                bool bList = false;                                                    // 20261006 ZJH 表在不在
                BvXmlIn inList = inSet.sub(QString::fromLatin1(li.szList), &bList);    // 20261006 ZJH 表读取器
                if (!bList) {                                                          // 20261006 ZJH 表不在：整张保持缺省
                    continue;                                                          // 20261006 ZJH 下一张
                }
                for (int k = 0; k < kMaxPosNum; ++k) {                                 // 20261006 ZJH 逐位置，边界 = 10
                    bool bOn = (*li.pArr)[static_cast<std::size_t>(k)];                // 20261006 ZJH 缺键保留缺省
                    if (!inList.readBool(QStringLiteral("Pos%1").arg(k), BvKeyRule::Quiet, &bOn, pErr)) return false;   // 20261006 ZJH (BOOL)n
                    (*li.pArr)[static_cast<std::size_t>(k)] = bOn;                     // 20261006 ZJH 写回
                }
                // 20261006 ZJH 表里 Pos10 起多出来的键 BV 不读（MAXPOSNUM = 10），不保留
            }
            // 20261006 ZJH 四个组合框下标（存的是下标，07 §8.6；BV 两框为空时存 −1）
            if (!inSet.readInt(QStringLiteral("eObjectAlignPos"), BvKeyRule::Quiet, -1, 1024, &s.nObjectPos, pErr)) return false;
            // 20261031 ZJH 对象对位角度的下拉框下标
            if (!inSet.readInt(QStringLiteral("eObjectAlignAngle"), BvKeyRule::Quiet, -1, 1024, &s.nObjectAngle, pErr)) return false;
            // 20261031 ZJH 目标对位位置的下拉框下标
            if (!inSet.readInt(QStringLiteral("eTargetAlignPos"), BvKeyRule::Quiet, -1, 1024, &s.nTargetPos, pErr)) return false;
            // 20261031 ZJH 目标对位角度的下拉框下标
            if (!inSet.readInt(QStringLiteral("eTargetAlignAngle"), BvKeyRule::Quiet, -1, 1024, &s.nTargetAngle, pErr)) return false;
            if (!inSet.readBool(QStringLiteral("OnlyUsedObject"), BvKeyRule::Quiet, &s.bOnlyUsedObject, pErr)) return false;   // 20261006 ZJH 尺寸复核用
            if (!inSet.readBool(QStringLiteral("OnlyUsedTarget"), BvKeyRule::Quiet, &s.bOnlyUsedTarget, pErr)) return false;   // 20261006 ZJH 尺寸复核用
            BvXmlIn::keepRest(&oBv, QStringLiteral("AlignPosSet"), inSet);             // 20261006 ZJH 多出来的键原样
        }
    }
    if (!in.readBool(QStringLiteral("AlnOffsetReverseX"), BvKeyRule::Required, &p.outputReverse.bReverseX, pErr)) return false;   // 20261005 ZJH 输出 X 反向
    if (!in.readBool(QStringLiteral("AlnOffsetReverseY"), BvKeyRule::Required, &p.outputReverse.bReverseY, pErr)) return false;   // 20261005 ZJH 输出 Y 反向
    if (!in.readBool(QStringLiteral("AlnOffsetReverseD"), BvKeyRule::Required, &p.outputReverse.bReverseD, pErr)) return false;   // 20261005 ZJH 输出 D 反向
    // 20261005 ZJH 目标固定补偿（P2 求取，P1 只往返）
    if (!in.readBool(QStringLiteral("EnableAlnTargetFixOffset"), BvKeyRule::Required, &p.bTargetFixOffsetEnable, pErr)) return false;   // 20261005 ZJH 开关
    if (!in.readInt(QStringLiteral("TargetFixOffsetType"), BvKeyRule::Required, 0, 1, &p.nTargetFixOffsetType, pErr)) return false;     // 20261005 ZJH 0 产品 / 1 二维码
    for (int n = 0; n < kOffsetGroupCount; ++n) {                                     // 20261005 ZJH 25 组（必需）
        // 20261031 ZJH 第 n 组目标固定补偿，读 X、Y、D，未知键并进原样内容
        if (!readOffsetEntry(in, QStringLiteral("AlnTargetFixOffset%1").arg(n), &p.arrTargetFixOffset[static_cast<std::size_t>(n)], &oBv, pErr)) return false;
    }
    // 20261006 ZJH ---- P2-2a 接线的四组（BV 全部必需，VBA:21902、22072、22276-22293、23209）----
    // 20261006 ZJH 对角补偿模式（界面只有 0 / 1 两项，其它值按越界拒绝）
    if (!in.readInt(QStringLiteral("PositionModeInfo"), BvKeyRule::Required, 0, 1, &p.nPositionMode, pErr)) return false;
    {
        BvXmlIn inSize(nullptr, strRel, QString(), ctx.pReport);                                   // 20261006 ZJH 产品尺寸段
        if (!in.subRequired(QStringLiteral("ProductSizeInfo"), &inSize, pErr)) return false;       // 20261006 ZJH 段必需（缺了 goto LoadFailed）
        ProductSizeInfo& z = p.size;                                                               // 20261006 ZJH 简写
        if (!inSize.readDouble(QStringLiteral("ObjectL1"), BvKeyRule::Required, &z.dObjectL1, pErr)) return false;   // 20261006 ZJH 对象长
        if (!inSize.readDouble(QStringLiteral("ObjectW1"), BvKeyRule::Required, &z.dObjectW1, pErr)) return false;   // 20261006 ZJH 对象宽
        if (!inSize.readDouble(QStringLiteral("TargetL2"), BvKeyRule::Required, &z.dTargetL2, pErr)) return false;   // 20261006 ZJH 目标长
        if (!inSize.readDouble(QStringLiteral("TargetW2"), BvKeyRule::Required, &z.dTargetW2, pErr)) return false;   // 20261006 ZJH 目标宽
        if (!inSize.readBool(QStringLiteral("OffsetXYEnable"), BvKeyRule::Required, &z.bOffsetXYEnable, pErr)) return false;   // 20261006 ZJH 叠加尺寸差
        if (!inSize.readDouble(QStringLiteral("OffsetF1"), BvKeyRule::Required, &z.dF1, pErr)) return false;         // 20261006 ZJH X 向边距
        if (!inSize.readDouble(QStringLiteral("OffsetF2"), BvKeyRule::Required, &z.dF2, pErr)) return false;         // 20261006 ZJH Y 向边距
        BvXmlIn::keepRest(&oBv, QStringLiteral("ProductSizeInfo"), inSize);                        // 20261006 ZJH 多出来的键原样
    }
    if (!in.readBool(QStringLiteral("EnableEightShapeAlign"), BvKeyRule::Required, &p.eightShape.bEnable, pErr)) return false;   // 20261006 ZJH 八字开关
    {
        int nEightMode = 0;                                                                        // 20261006 ZJH 八字模式原值
        // 20261031 ZJH 先按原值读，不限范围，下面再归一成 0 或 1
        if (!in.readInt(QStringLiteral("EightShapeAlignMode"), BvKeyRule::Required, INT_MIN, INT_MAX, &nEightMode, pErr)) return false;
        p.eightShape.nMode = (nEightMode == 0) ? 0 : 1;                                            // 20261006 ZJH BV 存 (BOOL)n、运行时只判 == 0：非 0 一律逆八字
    }
    if (!in.readDouble(QStringLiteral("EightShapeAngle"), BvKeyRule::Required, &p.eightShape.dAngleDeg, pErr)) return false;     // 20261006 ZJH 八字角（度）
    // 20261006 ZJH 八字开着、但位置数组合不是「不分离 2 / 分离 4 / 分离 8」：BV 取两 Mark 距离那一步返回 FALSE，每次对位都失败（不设错误码）——照导、提示
    if (p.eightShape.bEnable) {
        double dDummy = 0.0;                                                                       // 20261006 ZJH 只为探形态
        const std::vector<CoordPos> vecTwo(2);                                                     // 20261006 ZJH 两个零点（只看形态是否被接受）
        // 20261031 ZJH 用两个零点探一下当前位置组合能否取到两 Mark 距离
        if (eightShapeMarkDistance(vecTwo, ws.layout(), &dDummy) != AlignStatus::Ok) {
            // 20261031 ZJH 报告记一条告警，说明这个组合下八字对位每次都失败
            ctx.pReport->add(BvImportItemKind::Warning, in.where(QStringLiteral("EnableEightShapeAlign")),
                             QCoreApplication::translate("BvImport", "八字对位已启用，但位置数 %1 的组合下 BV 取不到两 Mark 距离、每次对位都会失败（只认不分离 2 位 / 分离 4 位 / 分离 8 位）；照导")
                                 .arg(ws.nPositionNum));
        }
    }
    {
        BvXmlIn inArea(nullptr, strRel, QString(), ctx.pReport);                                   // 20261006 ZJH 分区域补偿段
        if (!in.subRequired(QStringLiteral("AlignOffsetByArea"), &inArea, pErr)) return false;     // 20261006 ZJH 段必需
        AlignOffsetByArea& a = p.regionOffset;                                                     // 20261006 ZJH 简写
        if (!inArea.readBool(QStringLiteral("Enable"), BvKeyRule::Required, &a.bEnable, pErr)) return false;               // 20261006 ZJH 启用
        if (!inArea.readInt(QStringLiteral("AreaRowNum"), BvKeyRule::Required, 0, 1000, &a.nRows, pErr)) return false;     // 20261006 ZJH 行数
        if (!inArea.readInt(QStringLiteral("AreaColNum"), BvKeyRule::Required, 0, 1000, &a.nCols, pErr)) return false;     // 20261006 ZJH 列数
        if (!inArea.readDouble(QStringLiteral("SearchStartX"), BvKeyRule::Required, &a.dStartX, pErr)) return false;       // 20261006 ZJH 起点 X（像素）
        if (!inArea.readDouble(QStringLiteral("SearchStartY"), BvKeyRule::Required, &a.dStartY, pErr)) return false;       // 20261006 ZJH 起点 Y
        if (!inArea.readDouble(QStringLiteral("SearchWidth"), BvKeyRule::Required, &a.dWidth, pErr)) return false;         // 20261006 ZJH 宽
        if (!inArea.readDouble(QStringLiteral("SearchHeight"), BvKeyRule::Required, &a.dHeight, pErr)) return false;       // 20261006 ZJH 高
        if (!inArea.readInt(QStringLiteral("SearchType"), BvKeyRule::Required, -1000000, 1000000, &a.nSearchType, pErr)) return false;   // 20261006 ZJH 中点来源
        BvXmlIn::keepRest(&oBv, QStringLiteral("AlignOffsetByArea"), inArea);                      // 20261006 ZJH 多出来的键原样
        // 20261006 ZJH 启用了但行列不合法：BV 运行期按 0 列 / 0 行除（格宽无穷，D-113）——报错不导入（行 × 列 > 25 界面也存不出来）
        if (a.bEnable && validateRegionOffsetConfig(a) != AlignStatus::Ok) {
            // 20261031 ZJH 报出出处与行列数
            return fail(pErr, QCoreApplication::translate("BvImport", "%1：分区域补偿已启用，但行 %2 × 列 %3 不在 1..25 内（行、列都至少 1，S-OFS-09），不导入")
                                  .arg(inArea.whereSelf()).arg(a.nRows).arg(a.nCols));
        }
    }
    // 20261006 ZJH ---- P2-3 虚拟（VObjectEnable 与 ProductPositionVirtualInfo 四键 BV 必需，缺了 goto LoadFailed，VBA:22139-22178、23694-23700）----
    if (!in.readBool(QStringLiteral("VObjectEnable"), BvKeyRule::Required, &p.bVirtualObjectEnable, pErr)) return false;   // 20261006 ZJH 虚拟对象使能
    // 20261007 ZJH P2-3 评审 m6：BV vcBaseVisionAlign::GetVirtualObjectMarkEnable（vsBaseVisionAlign.cpp:59197-59214）在平台选项
    // ShowVirtualObjectTemplate 关着（缺键按 0，结构缺省 FALSE）时把当前品种内存里的使能改成 FALSE；运行页刷新按钮时就调它
    //（DlgVisionRunAlignInfo.cpp:1114 / 1312），之后任一次存品种落盘 0、对位工具下次重载按没开跑。
    // 20261007 ZJH P2-5b D-175 主会话裁定：导入时有效值 = VObjectEnable ∧ ShowVirtualObjectTemplate（与 BV 稳态一致：运行页一刷新就关掉），
    // 告警点名；不做运行期门控（Quartz 没有这个平台选项）
    if (p.bVirtualObjectEnable && platformOptionSwitch(ws, "ShowVirtualObjectTemplate") == 0) {
        p.bVirtualObjectEnable = false;   // 20261007 ZJH 按 BV 稳态导成 0
        // 20261031 ZJH 报告记一条告警，并以平台选项键名作标识
        ctx.pReport->add(BvImportItemKind::Warning, in.where(QStringLiteral("VObjectEnable")),
                         QCoreApplication::translate("BvImport", "虚拟对象 Mark 已启用，但平台选项 ShowVirtualObjectTemplate（显示虚拟对象模板）关着：BV 运行页一刷新就把"
                                                                 "当前品种内存里的虚拟对象使能改成 0、之后存品种落盘 0，对位按没开跑——Quartz 按这个稳态导成 0"
                                                                 "（差异登记表 D-175）；要用虚拟对象，导入后在对位窗口品种页打开"),
                         QStringLiteral("ShowVirtualObjectTemplate"));
    }
    {
        // 20261006 ZJH 偏移表项数 = N·(1+扩展数)（开多标定扩展时；否则 N，VBA:23701-23709 SetVirtualObjectMarkPatternNum）；VObjectPatNum 键 BV 加载时
        // 不读（按平台重算），原样留在 extra。缺的 Offset<k> 按 0（BV resize 补零）
        const int nPat = ws.nPositionNum * (1 + ws.nCalibExtensionNum);                // 20261006 ZJH 项数
        p.vecVirtualObjectOffset = QVector<OffsetEntry>(nPat);                          // 20261006 ZJH 全 0 起
        bool bFound = false;                                                            // 20261006 ZJH 有没有偏移段
        BvXmlIn inOff = in.sub(QStringLiteral("VObjectOffset"), &bFound);               // 20261006 ZJH 整段可选（BV 找不到不报错）
        if (bFound) {  // 20261031 ZJH 偏移段在才逐项读
            QJsonObject oOffRest;                                                       // 20261006 ZJH 各项里多出来的键
            for (int k = 0; k < nPat; ++k) {                                            // 20261006 ZJH 逐项，边界 = 项数
                bool bOne = false;                                                      // 20261006 ZJH 这一项写没写
                BvXmlIn inOne = inOff.sub(QStringLiteral("Offset%1").arg(k), &bOne);    // 20261006 ZJH Offset<k>
                if (!bOne) {                                                            // 20261006 ZJH 没写：保持 0
                    continue;                                                           // 20261006 ZJH 下一项
                }
                OffsetEntry& e = p.vecVirtualObjectOffset[k];                           // 20261006 ZJH 这一项
                if (!inOne.readDouble(QStringLiteral("X"), BvKeyRule::Required, &e.dX, pErr)) return false;   // 20261006 ZJH Mark 坐标系 x（mm；项在则必需）
                if (!inOne.readDouble(QStringLiteral("Y"), BvKeyRule::Required, &e.dY, pErr)) return false;   // 20261006 ZJH Mark 坐标系 y
                if (!inOne.readDouble(QStringLiteral("D"), BvKeyRule::Required, &e.dD, pErr)) return false;   // 20261006 ZJH 角度（BV 恒 0，只为往返）
                BvXmlIn::keepRest(&oOffRest, QStringLiteral("Offset%1").arg(k), inOne);   // 20261006 ZJH 多出来的键原样
            }
            const QJsonObject oOffOther = inOff.rest();                                 // 20261006 ZJH 项数之外的 Offset<k> 等（BV 不读）
            for (auto it = oOffOther.begin(); it != oOffOther.end(); ++it) {            // 20261031 ZJH 把这些原样并进剩余内容
                oOffRest.insert(it.key(), it.value());                                  // 20261006 ZJH 合进去
            }
            if (!oOffRest.isEmpty()) {                                                  // 20261006 ZJH 有剩才写
                oBv.insert(QStringLiteral("VObjectOffset"), oOffRest);                  // 20261006 ZJH 原样
            }
        }
        // 20261006 ZJH 开着虚拟对象、位置数组合 BV 求不出 Mark 坐标系（分离只认 4 位、不分离只认 2..6 位）：每次对位都在虚拟点转换处失败——照导、提示
        double dDummy = 0.0;                                                            // 20261006 ZJH 只为探形态
        // 20261031 ZJH 开着虚拟对象时用一组零点探 Mark 坐标系能否求出
        if (p.bVirtualObjectEnable && virtualObjectAxisDeg(std::vector<Vec2>(static_cast<std::size_t>(ws.nPositionNum)), ws.layout(), true, &dDummy)
                                          == AlignStatus::NotSupported) {
            // 20261031 ZJH 报告记一条告警，带上位置数与是否分离
            ctx.pReport->add(BvImportItemKind::Warning, in.where(QStringLiteral("VObjectEnable")),
                             QCoreApplication::translate("BvImport", "虚拟对象 Mark 已启用，但位置数 %1（%2）的组合 BV 求不出 Mark 坐标系、每次对位都失败（只认分离 4 位 / 不分离 2–6 位）；照导")
                                 .arg(ws.nPositionNum)
                                 .arg(ws.bTargetObjectSeparate ? QCoreApplication::translate("BvImport", "分离") : QCoreApplication::translate("BvImport", "不分离")));
        }
    }
    {
        BvXmlIn inPv(nullptr, strRel, QString(), ctx.pReport);                                       // 20261006 ZJH 位置虚拟段
        if (!in.subRequired(QStringLiteral("ProductPositionVirtualInfo"), &inPv, pErr)) return false;  // 20261006 ZJH 段必需
        PositionVirtualInfo& v = p.positionVirtual;                                                   // 20261006 ZJH 简写
        if (!inPv.readBool(QStringLiteral("EnableObjectPositionVirtualMode"), BvKeyRule::Required, &v.bObjectEnable, pErr)) return false;   // 20261006 ZJH 对象侧
        if (!inPv.readBool(QStringLiteral("EnableTargetPositionVirtualMode"), BvKeyRule::Required, &v.bTargetEnable, pErr)) return false;   // 20261006 ZJH 目标侧
        // 20261006 ZJH 模式只收 0..3（界面只有四项；BV 对其它值各处 switch 落 default 回失败），越界按 A 阶段裁定拒绝
        if (!inPv.readInt(QStringLiteral("ObjectPositionVirtualMode"), BvKeyRule::Required, 0, 3, &v.nObjectMode, pErr)) return false;
        // 20261031 ZJH 目标侧位置虚拟模式，只收 0 到 3
        if (!inPv.readInt(QStringLiteral("TargetPositionVirtualMode"), BvKeyRule::Required, 0, 3, &v.nTargetMode, pErr)) return false;
        BvXmlIn::keepRest(&oBv, QStringLiteral("ProductPositionVirtualInfo"), inPv);                  // 20261006 ZJH 多出来的键原样
        // 20261006 ZJH 品种开了位置虚拟、平台级总开关关着：BV 对位与拍照位置选择处处先判总开关，品种标志不起作用——照导、说明
        if ((v.bObjectEnable || v.bTargetEnable) && !ws.options.bPositionVirtualMode) {
            // 20261031 ZJH 记一条已保留，说明总开关关着时品种标志不起作用
            flagMarked(ctx, inPv.whereSelf(), QStringLiteral("ProductPositionVirtualInfo"),
                       QCoreApplication::translate("BvImport", "位置虚拟的品种标志开着，但平台选项 EnableTargetAndObjectPositionVirtualMode 关着：BV 不执行，原样保留"));
        }
    }
    // 20261005 ZJH ---- E / F：P2+ 的必需段只查在不在（内容原样）----
    for (const char* szKey : kRequiredP2Sections) {                                   // 20261005 ZJH 逐个
        if (!in.requirePresent(QString::fromLatin1(szKey), pErr)) return false;       // 20261005 ZJH 缺了 BV 整份失败
    }
    // 20261007 ZJH P2-3 评审 m7：关联模板四键只在分离工位必需（不分离工位 BV 不找：缺了照导、在也原样留着）
    if (ws.bTargetObjectSeparate) {
        for (const char* szKey : kSeparateOnlySections) {                             // 20261007 ZJH 逐个
            if (!in.requirePresent(QString::fromLatin1(szKey), pErr)) return false;   // 20261007 ZJH 缺了 BV 整份失败
        }
    }
    // 20261005 ZJH ---- F 模板相关 ----
    if (!readTemplateSide(in, QStringLiteral("Target"), ws.nPositionNum, &p.target, &oBv, pErr)) return false;   // 20261005 ZJH 目标侧
    if (!readTemplateSide(in, QStringLiteral("Object"), ws.nPositionNum, &p.object, &oBv, pErr)) return false;   // 20261005 ZJH 对象侧
    // 20261005 ZJH ---- 开关：不支持 / 标记（只看不登记，原值留在 extra）----
    for (const ProductSwitch& sw : kUnsupportedProductSwitches) {                     // 20261005 ZJH 不支持表
        const QString strPath = QString::fromLatin1(sw.szPath);                       // 20261005 ZJH 键路径
        if (in.peekInt(strPath, 0) != 0) {                                            // 20261005 ZJH 开着
            // 20261031 ZJH 报告点名不支持，并记进品种的不支持标识
            flagUnsupported(ctx, in.where(strPath), QString::fromLatin1(sw.szCode),
                            QCoreApplication::translate("BvImport", "%1已启用，暂不支持").arg(QCoreApplication::translate("BvImport", sw.szWhat)), pUnsupported);
        }
    }
    // 20261007 ZJH P2-3 评审 m7：关联标定开关只在分离工位判（BV 只在分离时读；不分离工位开着也不执行，原值原样留在 extra）
    if (ws.bTargetObjectSeparate) {
        const ProductSwitch& sw = kSeparateOnlyUnsupportedSwitch;                     // 20261007 ZJH 关联标定
        const QString strPath = QString::fromLatin1(sw.szPath);                       // 20261007 ZJH 键路径
        if (in.peekInt(strPath, 0) != 0) {                                            // 20261007 ZJH 开着
            // 20261031 ZJH 报告点名关联标定不支持，并记进品种的不支持标识
            flagUnsupported(ctx, in.where(strPath), QString::fromLatin1(sw.szCode),
                            QCoreApplication::translate("BvImport", "%1已启用，暂不支持").arg(QCoreApplication::translate("BvImport", sw.szWhat)), pUnsupported);
        }
    }
    for (const ProductSwitch& sw : kMarkedProductSwitches) {                          // 20261005 ZJH 标记表
        const QString strPath = QString::fromLatin1(sw.szPath);                       // 20261005 ZJH 键路径
        if (in.peekInt(strPath, 0) != 0) {                                            // 20261005 ZJH 开着
            // 20261031 ZJH 报告记一条已原样保留、暂不执行
            flagMarked(ctx, in.where(strPath), QString::fromLatin1(sw.szCode),
                       QCoreApplication::translate("BvImport", "%1已启用：原样保留，暂不执行").arg(QCoreApplication::translate("BvImport", sw.szWhat)));
        }
    }
    for (const GatedProductSwitch& sw : kGatedProductSwitches) {                      // 20261005 ZJH 受平台级总开关管的品种开关
        const QString strPath = QString::fromLatin1(sw.szPath);                       // 20261005 ZJH 品种级键路径
        if (in.peekInt(strPath, 0) == 0) {                                            // 20261005 ZJH 品种标志关着：BV 也不执行
            continue;                                                                 // 20261005 ZJH 下一个
        }
        const QString strWhat = QCoreApplication::translate("BvImport", sw.szWhat);   // 20261005 ZJH 说明
        const QString strGate = QString::fromLatin1(sw.szGate);                       // 20261005 ZJH 总开关键名
        if (platformOptionSwitch(ws, sw.szGate) != 0) {                               // 20261005 ZJH 平台级也开着：BV 真的会执行
            // 20261031 ZJH 报告点名不支持并记标识，说明平台级总开关也开着
            flagUnsupported(ctx, in.where(strPath), QString::fromLatin1(sw.szCode),
                            QCoreApplication::translate("BvImport", "%1已启用（平台选项 %2 也开着，BV 会执行），暂不支持").arg(strWhat, strGate), pUnsupported);
        } else {                                                                      // 20261005 ZJH 平台级关着：品种标志在 BV 里不起作用
            // 20261031 ZJH 记一条已保留，说明平台级总开关关着所以 BV 不执行
            flagMarked(ctx, in.where(strPath), QString::fromLatin1(sw.szCode),
                       QCoreApplication::translate("BvImport", "%1的品种标志开着，但平台选项 %2 关着：BV 不执行，原样保留，暂不执行").arg(strWhat, strGate));
        }
    }
    // 20261005 ZJH 其余段原样（自选点、焊接、八字、折弯、实时补偿、分区、虚拟对象、关联、检测、多标记点、模板曝光其余类…）
    const QJsonObject oRest = in.rest();                                              // 20261005 ZJH 没登记过的
    for (auto it = oRest.begin(); it != oRest.end(); ++it) {                          // 20261005 ZJH 合进 oBv
        oBv.insert(it.key(), it.value());                                             // 20261005 ZJH 原样
    }
    p.extra.insert(QStringLiteral("bvAlignParam"), oBv);                              // 20261005 ZJH AlignParam 的原样部分
    const QJsonObject oRootRest = inRoot.rest();                                      // 20261005 ZJH JobConfig 下其余（二维码标定参数 CalibDMcodeParam）
    if (!oRootRest.isEmpty()) {                                                       // 20261005 ZJH 有才写
        p.extra.insert(QStringLiteral("bvJobConfig"), oRootRest);                     // 20261005 ZJH 原样
    }
    *pOut = p;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读 Camera.xml（品种级曝光增益，S-CFG-13）：文件不在 = 切品种不改相机（BV 直接返回成功）
bool readProductCameras(Ctx& ctx, const AlignWorkstationConfig& ws, const QString& strRel, QVector<AlignProductCamera>* pOut, QString* pErr) {
    pOut->clear();                                                                    // 20261005 ZJH 缺省：没有品种级相机参数
    BvXmlNode root;                                                                   // 20261005 ZJH 元素树
    bool bExists = false;                                                             // 20261005 ZJH 在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;         // 20261005 ZJH 坏文件：报错（BV 会读不到、这个品种切换时不改相机——静默，不照抄）
    if (!bExists) {                                                                   // 20261005 ZJH 没有文件：正常
        return true;                                                                  // 20261005 ZJH 空表
    }
    if (root.strTag != QStringLiteral("CamParam")) {                                  // 20261005 ZJH 根不对：BV 返回 FALSE，不改相机
        // 20261031 ZJH 报告记一条告警，说明按空的品种级相机表导入
        ctx.pReport->add(BvImportItemKind::Warning, strRel,
                         QCoreApplication::translate("BvImport", "根元素是 %1 不是 CamParam：BV 切这个品种时不改相机，照此导入为空").arg(root.strTag));
        return true;                                                                  // 20261005 ZJH 空表
    }
    BvXmlIn in(&root, strRel, QStringLiteral("CamParam"), ctx.pReport);               // 20261005 ZJH 读取器
    for (int i = 0; i < ws.nCameraNum && i <= kMaxCameraIndex; ++i) {                 // 20261005 ZJH 逐台相机，边界 = 相机数（BV m_nCamNum）
        bool bFound = false;                                                          // 20261005 ZJH 这台在不在
        BvXmlIn inCam = in.sub(QStringLiteral("CamParam%1").arg(i), &bFound);         // 20261005 ZJH CamParam<i>
        if (!bFound) {                                                                // 20261005 ZJH 不在：BV 跳过这台（不改它）
            continue;                                                                 // 20261005 ZJH 下一台
        }
        // 20261005 ZJH 曝光、增益必需：缺了 BV 立即返回 FALSE，这台与后面各台都不改（前面已改的保留）
        if (!inCam.exists(QStringLiteral("Shutter")) || !inCam.exists(QStringLiteral("Gain"))) {
            // 20261031 ZJH 报告记一条告警，说明只导入了前面几台
            ctx.pReport->add(BvImportItemKind::Warning, inCam.whereSelf(),
                             QCoreApplication::translate("BvImport", "缺 Shutter 或 Gain：BV 切品种时从这台相机起都不改，照此只导入前 %1 台").arg(i));
            break;                                                                    // 20261005 ZJH 停止
        }
        AlignProductCamera c;                                                         // 20261005 ZJH 一台
        c.nCamIndex = i;                                                              // 20261005 ZJH 相机号
        if (!inCam.readDouble(QStringLiteral("Shutter"), BvKeyRule::Required, 0.0, 1.0e7, &c.dShutterMs, pErr)) return false;   // 20261005 ZJH 曝光 ms
        if (!inCam.readDouble(QStringLiteral("Gain"), BvKeyRule::Required, &c.dGain, pErr)) return false;                      // 20261005 ZJH 增益
        if (inCam.exists(QStringLiteral("GammaEnable"))) {                            // 20261005 ZJH 可选：Gamma 开关
            bool bValue = false;                                                      // 20261005 ZJH 值
            // 20261031 ZJH 读 Gamma 开关，不记报告
            if (!inCam.readBool(QStringLiteral("GammaEnable"), BvKeyRule::Quiet, &bValue, pErr)) return false;
            c.optGammaEnable = bValue;                                                // 20261005 ZJH 设上
        }
        if (inCam.exists(QStringLiteral("Gamma"))) {                                  // 20261005 ZJH 可选：Gamma
            double dValue = 1.0;                                                      // 20261005 ZJH 值
            // 20261031 ZJH 读 Gamma 值，不记报告
            if (!inCam.readDouble(QStringLiteral("Gamma"), BvKeyRule::Quiet, &dValue, pErr)) return false;
            c.optGamma = dValue;                                                      // 20261005 ZJH 设上
        }
        if (inCam.exists(QStringLiteral("CalibTargetShutter"))) {                     // 20261005 ZJH 可选：关联曝光
            double dValue = 0.0;                                                      // 20261005 ZJH 值
            // 20261031 ZJH 读关联曝光，不记报告
            if (!inCam.readDouble(QStringLiteral("CalibTargetShutter"), BvKeyRule::Quiet, &dValue, pErr)) return false;
            c.optCalibTargetShutterMs = dValue;                                       // 20261005 ZJH 设上
        }
        // 20261005 ZJH 可选：触发四项（−1 不触发）
        const struct { const char* szKey; std::optional<int>* pOpt; int nMin; int nMax; } aTrig[] = {
            // 20261031 ZJH 触发模式、激活方式、触发源、延时四项的键名与取值范围，触发模式负 1 表示不触发
            {"PTTriggerMode", &c.optTriggerMode, -1, 100},
            {"PTTriggerActivation", &c.optTriggerActivation, 0, 100},
            {"PTTriggerSource", &c.optTriggerSource, 0, 100},
            {"ulTriggerDelay", &c.optTriggerDelayUs, 0, 100000000},
        };
        for (const auto& t : aTrig) {                                                 // 20261005 ZJH 逐项
            const QString strKey = QString::fromLatin1(t.szKey);                      // 20261005 ZJH 键名
            if (inCam.exists(strKey)) {                                               // 20261005 ZJH 写了才设
                int nValue = 0;                                                       // 20261005 ZJH 值
                if (!inCam.readInt(strKey, BvKeyRule::Quiet, t.nMin, t.nMax, &nValue, pErr)) return false;   // 20261005 ZJH 读（越界报错）
                *t.pOpt = nValue;                                                     // 20261005 ZJH 设上
            }
        }
        c.extra = inCam.rest();                                                       // 20261005 ZJH DeviceID、分辨率、共享相机等原样
        pOut->push_back(c);                                                           // 20261005 ZJH 收下
    }
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 读一个 SearchData 槽（TargetResult<i> / ObjectResult<i>；全部可选，VBA:16381 起）
bool readSearchSlot(BvXmlIn& in, AlignSearchSlot* pOut, QString* pErr) {
    AlignSearchSlot s;   // 20261005 ZJH 从缺省起（Valid=false）
    {
        BvXmlIn inAxis = in.sub(QStringLiteral("PlatAxisPos"));   // 20261005 ZJH 拍照时平台轴位（轴位槽）
        if (!inAxis.readDouble(QStringLiteral("PosX"), BvKeyRule::Quiet, &s.axisPlatform.dX, pErr)) return false;   // 20261005 ZJH X
        if (!inAxis.readDouble(QStringLiteral("PosY"), BvKeyRule::Quiet, &s.axisPlatform.dY, pErr)) return false;   // 20261005 ZJH Y
        if (!inAxis.readDouble(QStringLiteral("PosD"), BvKeyRule::Quiet, &s.axisPlatform.dD, pErr)) return false;   // 20261005 ZJH D
        BvXmlIn::keepRest(&s.extra, QStringLiteral("PlatAxisPos"), inAxis);   // 20261005 ZJH 未知键原样
    }
    {
        BvXmlIn inCam = in.sub(QStringLiteral("CamAxisPos"));     // 20261005 ZJH 相机轴位（P6）
        // 20261031 ZJH 相机轴 X
        if (!inCam.readDouble(QStringLiteral("PosX"), BvKeyRule::Quiet, &s.vCamAxis.dX, pErr)) return false;
        // 20261031 ZJH 相机轴 Y
        if (!inCam.readDouble(QStringLiteral("PosY"), BvKeyRule::Quiet, &s.vCamAxis.dY, pErr)) return false;
        BvXmlIn::keepRest(&s.extra, QStringLiteral("CamAxisPos"), inCam);       // 20261031 ZJH 相机轴段其余键原样
    }
    {
        BvXmlIn inCamPlat = in.sub(QStringLiteral("CamAxisPlatformAxisPos"));   // 20261005 ZJH 相机所在轴位（P6）
        // 20261031 ZJH 相机所在轴 X
        if (!inCamPlat.readDouble(QStringLiteral("PosX"), BvKeyRule::Quiet, &s.vCamAxisPlatform.dX, pErr)) return false;
        // 20261031 ZJH 相机所在轴 Y
        if (!inCamPlat.readDouble(QStringLiteral("PosY"), BvKeyRule::Quiet, &s.vCamAxisPlatform.dY, pErr)) return false;
        BvXmlIn::keepRest(&s.extra, QStringLiteral("CamAxisPlatformAxisPos"), inCamPlat);  // 20261031 ZJH 该段其余键原样
    }
    {
        BvXmlIn inImg = in.sub(QStringLiteral("ImagePos"));       // 20261005 ZJH 图像结果
        if (!inImg.readBool(QStringLiteral("Valid"), BvKeyRule::Quiet, &s.bValid, pErr)) return false;            // 20261005 ZJH 有效（恢复后就是 OK 状态，C-04）
        if (!inImg.readDouble(QStringLiteral("ImageX"), BvKeyRule::Quiet, &s.coord.vPos.dX, pErr)) return false;  // 20261005 ZJH 主点 X
        if (!inImg.readDouble(QStringLiteral("ImageY"), BvKeyRule::Quiet, &s.coord.vPos.dY, pErr)) return false;  // 20261005 ZJH 主点 Y
        if (!inImg.readDouble(QStringLiteral("ImageD"), BvKeyRule::Quiet, &s.coord.dAngle, pErr)) return false;   // 20261005 ZJH 主点角度
        for (int k = 0; k < kAuxPointCount; ++k) {                                // 20261005 ZJH 4 个辅助点，边界 = 4
            const std::size_t uk = static_cast<std::size_t>(k);                   // 20261005 ZJH 下标
            // 20261031 ZJH 第 k 个辅助点 X
            if (!inImg.readDouble(QStringLiteral("ImageAuxiliaryX%1").arg(k), BvKeyRule::Quiet, &s.coord.arrAux[uk].dX, pErr)) return false;
            // 20261031 ZJH 第 k 个辅助点 Y
            if (!inImg.readDouble(QStringLiteral("ImageAuxiliaryY%1").arg(k), BvKeyRule::Quiet, &s.coord.arrAux[uk].dY, pErr)) return false;
            // 20261031 ZJH 第 k 个辅助点角度
            if (!inImg.readDouble(QStringLiteral("ImageAuxiliaryD%1").arg(k), BvKeyRule::Quiet, &s.coord.arrAuxAngle[uk], pErr)) return false;
        }
        BvXmlIn::keepRest(&s.extra, QStringLiteral("ImagePos"), inImg);  // 20261031 ZJH 图像结果段其余键原样
    }
    const QJsonObject oRest = in.rest();                       // 20261005 ZJH 槽里其余节点（贴合轴等）
    for (auto it = oRest.begin(); it != oRest.end(); ++it) {   // 20261005 ZJH 平铺进槽 extra
        s.extra.insert(it.key(), it.value());                  // 20261005 ZJH 原样
    }
    *pOut = s;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261006 ZJH P2-2a：读一组「TargetResult<i> / ObjectResult<i>」槽（扩展节点与多目标节点里同构）；槽缺失保持缺省。坏槽返回假
bool readSearchSlotGroup(BvXmlIn& inGroup, const QString& strPrefix, int nCount, QVector<AlignSearchSlot>* pvecSlots, QString* pErr) {
    for (int i = 0; i < nCount && i < pvecSlots->size(); ++i) {                   // 20261006 ZJH 逐位置，边界 = 位置数
        bool bFound = false;                                                      // 20261006 ZJH 槽在不在
        BvXmlIn inSlot = inGroup.sub(strPrefix + QString::number(i), &bFound);    // 20261006 ZJH 槽读取器
        if (bFound && !readSearchSlot(inSlot, &(*pvecSlots)[i], pErr)) {          // 20261006 ZJH 坏槽
            return false;                                                         // 20261006 ZJH 交给调用方按空缓存
        }
    }
    return true;   // 20261006 ZJH 成功
}

// 20261005 ZJH 读 SearchData.xml（缓存：坏了只告警、按空缓存起，S-CFG-17 同口径）
// 20261006 ZJH P2-2a：bMultiTarget = 平台选项 EnableMutiTarget；扩展数取 shape.nExtensionNum（BV 只在开着时读这两类节点，VBA:16631-16927）
AlignSearchData readSearchData(Ctx& ctx, const AlignStoreShape& shape, bool bMultiTarget, const QString& strRel) {
    AlignSearchData data = AlignSearchData::makeDefault(shape);   // 20261005 ZJH 缺省：空缓存（两侧各 N 槽，Valid=false）
    BvXmlNode root;                                               // 20261005 ZJH 元素树
    bool bExists = false;                                         // 20261005 ZJH 在不在
    QString strErr;                                               // 20261005 ZJH 原因
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, &strErr)) {   // 20261005 ZJH 坏文件：告警，按空缓存
        // 20261031 ZJH 报告记一条告警，带上读不了的原因
        ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，按空缓存（%1）").arg(strErr));
        return data;   // 20261005 ZJH 空缓存
    }
    if (!bExists) {    // 20261005 ZJH 没有文件：正常（从没拍过或 SaveAlignPos=0）
        return data;   // 20261005 ZJH 空缓存
    }
    if (root.strTag != QStringLiteral("SearchData")) {   // 20261005 ZJH 根不对：BV 返回 FALSE 不恢复
        // 20261031 ZJH 报告记一条告警，说明根元素不对
        ctx.pReport->add(BvImportItemKind::Warning, strRel,
                         QCoreApplication::translate("BvImport", "根元素是 %1 不是 SearchData，按空缓存").arg(root.strTag));
        return data;   // 20261005 ZJH 空缓存
    }
    BvXmlIn in(&root, strRel, QStringLiteral("SearchData"), ctx.pReport);   // 20261005 ZJH 读取器
    AlignSearchData tmp = data;                                              // 20261005 ZJH 先读进临时：中途坏了整份按空缓存
    for (int i = 0; i < shape.nPositionNum; ++i) {                           // 20261005 ZJH 逐位置，边界 = 位置数（BV m_nPositionNum；两侧都有 N 槽，makeDefault 保证不越界）
        bool bFound = false;                                                 // 20261005 ZJH 槽在不在
        BvXmlIn inT = in.sub(QStringLiteral("TargetResult%1").arg(i), &bFound);   // 20261005 ZJH 目标槽
        if (bFound && !readSearchSlot(inT, &tmp.vecTarget[i], &strErr)) {   // 20261005 ZJH 坏槽
            // 20261031 ZJH 目标槽坏了，报告记告警后整份按空缓存
            ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，按空缓存（%1）").arg(strErr));
            return data;   // 20261005 ZJH 空缓存
        }
        BvXmlIn inO = in.sub(QStringLiteral("ObjectResult%1").arg(i), &bFound);   // 20261005 ZJH 对象槽
        if (bFound && !readSearchSlot(inO, &tmp.vecObject[i], &strErr)) {   // 20261005 ZJH 坏槽
            // 20261031 ZJH 对象槽坏了，报告记告警后整份按空缓存
            ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，按空缓存（%1）").arg(strErr));
            return data;   // 20261005 ZJH 空缓存
        }
    }
    // 20261006 ZJH P2-2a 扩展槽：开着多标定扩展才读（1 + 扩展数 组），节点 ProducetMultiExTarget<e> / ProducetMultiExObject<e>（原拼写 Producet）
    if (shape.nExtensionNum > 0) {
        AlignSearchExSlots exDefault;                                              // 20261006 ZJH 一组空槽
        exDefault.vecTarget.resize(shape.nPositionNum);                            // 20261006 ZJH 目标 N 个
        exDefault.vecObject.resize(shape.nPositionNum);                            // 20261006 ZJH 对象 N 个
        tmp.vecEx = QVector<AlignSearchExSlots>(1 + shape.nExtensionNum, exDefault);   // 20261006 ZJH 1 + 扩展数 组
        for (int e = 0; e < tmp.vecEx.size(); ++e) {                               // 20261006 ZJH 逐组
            bool bFound = false;                                                   // 20261006 ZJH 节点在不在
            BvXmlIn inExT = in.sub(QStringLiteral("ProducetMultiExTarget%1").arg(e), &bFound);   // 20261006 ZJH 目标扩展节点
            // 20261031 ZJH 节点在却读坏了，整份按空缓存
            if (bFound && !readSearchSlotGroup(inExT, QStringLiteral("TargetResult"), shape.nPositionNum, &tmp.vecEx[e].vecTarget, &strErr)) {
                // 20261031 ZJH 报告记一条告警，带上原因
                ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，按空缓存（%1）").arg(strErr));
                return data;   // 20261006 ZJH 空缓存
            }
            BvXmlIn inExO = in.sub(QStringLiteral("ProducetMultiExObject%1").arg(e), &bFound);   // 20261006 ZJH 对象扩展节点
            // 20261031 ZJH 节点在却读坏了，整份按空缓存
            if (bFound && !readSearchSlotGroup(inExO, QStringLiteral("ObjectResult"), shape.nPositionNum, &tmp.vecEx[e].vecObject, &strErr)) {
                // 20261031 ZJH 报告记一条告警，带上原因
                ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，按空缓存（%1）").arg(strErr));
                return data;   // 20261006 ZJH 空缓存
            }
        }
    }
    // 20261006 ZJH P2-2a 多目标槽：开着多目标才读（8 组），节点 MutiTargetResult<k>{TargetResult<i>, TargetResultOK}，缺 TargetResultOK 按 0
    if (bMultiTarget) {
        AlignSearchMultiTarget mtDefault;                                          // 20261006 ZJH 一组空槽
        mtDefault.vecTarget.resize(shape.nPositionNum);                            // 20261006 ZJH N 个
        tmp.vecMultiTarget = QVector<AlignSearchMultiTarget>(kBvMultiTargetMax, mtDefault);   // 20261006 ZJH 8 组
        for (int k = 0; k < tmp.vecMultiTarget.size(); ++k) {                      // 20261006 ZJH 逐组
            bool bFound = false;                                                   // 20261006 ZJH 节点在不在
            BvXmlIn inMt = in.sub(QStringLiteral("MutiTargetResult%1").arg(k), &bFound);   // 20261006 ZJH 多目标节点（原拼写 Muti）
            if (!bFound) {                                                         // 20261006 ZJH 不在：这一组保持空
                continue;                                                          // 20261006 ZJH 下一组
            }
            // 20261031 ZJH 多目标的位置槽或成功标志读坏了，整份按空缓存
            if (!readSearchSlotGroup(inMt, QStringLiteral("TargetResult"), shape.nPositionNum, &tmp.vecMultiTarget[k].vecTarget, &strErr) ||
                !inMt.readBool(QStringLiteral("TargetResultOK"), BvKeyRule::Quiet, &tmp.vecMultiTarget[k].bOk, &strErr)) {
                // 20261031 ZJH 报告记一条告警，带上原因
                ctx.pReport->add(BvImportItemKind::Warning, strRel, QCoreApplication::translate("BvImport", "读不了，按空缓存（%1）").arg(strErr));
                return data;   // 20261006 ZJH 空缓存
            }
        }
    }
    tmp.extra = in.rest();   // 20261005 ZJH 贴合轴等其余节点原样（原拼写）；20261006 ZJH 关着的扩展 / 多目标节点也原样留在这里
    return tmp;              // 20261005 ZJH 返回
}

// 20261005 ZJH 读 Jobs/Jobs.xml（必需；读取严格，PlatType 必须为 0，VBA:19116-19279）
bool readJobTable(Ctx& ctx, const PlatformRow& row, JobTableInfo* pOut, QString* pErr) {
    const QString strRel = row.wsDir() + QStringLiteral("/Jobs/Jobs.xml");            // 20261005 ZJH 品种总表
    BvXmlNode root;                                                                   // 20261005 ZJH 元素树
    bool bExists = false;                                                             // 20261005 ZJH 在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;         // 20261005 ZJH 坏文件报错
    if (!bExists) {                                                                   // 20261005 ZJH 没有品种表：BV 静默重建全部品种（X-15），不导入
        // 20261031 ZJH 报出品种总表缺失，说明 BV 会静默重建
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 不存在（BV 读不到品种表会静默用缺省重建全部品种，X-15），不导入").arg(strRel));
    }
    if (root.strTag != QStringLiteral("Jobs")) {                                      // 20261005 ZJH 根元素不对
        // 20261031 ZJH 报出根元素名不对
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：根元素是 %2，应为 Jobs").arg(strRel, root.strTag));
    }
    BvXmlIn in(&root, strRel, QStringLiteral("Jobs"), ctx.pReport);                   // 20261005 ZJH 读取器
    JobTableInfo t;                                                                   // 20261005 ZJH 结果
    int nPlatType = 0;                                                                // 20261005 ZJH 平台类型
    if (!in.readInt(QStringLiteral("PlatType"), BvKeyRule::Required, INT_MIN, INT_MAX, &nPlatType, pErr)) return false;   // 20261005 ZJH 必需
    if (nPlatType != 0) {                                                             // 20261005 ZJH 必须等于逻辑平台 XYD（0），否则 BV 加载失败
        // 20261031 ZJH 报出平台类型与逻辑平台不符
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 = %2 与逻辑平台 XYD（0）不符：BV 加载失败（S-CFG-14），不导入")
                              .arg(in.where(QStringLiteral("PlatType"))).arg(nPlatType));
    }
    if (!in.readInt(QStringLiteral("JobNum"), BvKeyRule::Required, 0, kAlignMaxProducts, &t.nCount, pErr)) return false;   // 20261005 ZJH 品种数
    if (!in.readInt(QStringLiteral("CurIndex"), BvKeyRule::Required, 0, std::max(0, t.nCount - 1), &t.nCurrent, pErr)) return false;   // 20261005 ZJH 当前品种（0 起，S-CFG-14）
    if (in.find(QStringLiteral("JobList")) == nullptr) {                              // 20261005 ZJH JobList 必需（只查在、不读值：内容只作提示）
        return in.requirePresent(QStringLiteral("JobList"), pErr);                    // 20261005 ZJH 报错（必返回假）
    }
    for (int i = 0; i < t.nCount; ++i) {                                              // 20261005 ZJH 名字缺省「------」
        t.lstNames << alignDefaultProductName();                                      // 20261005 ZJH 缺省名
        t.lstFamilyNames << QString();                                                // 20261005 ZJH 大品种名（没有映射为空）
    }
    BvXmlIn inFa(nullptr, strRel, QString(), ctx.pReport);                            // 20261005 ZJH 大品种列表读取器
    if (!in.subRequired(QStringLiteral("FaJobList"), &inFa, pErr)) return false;      // 20261005 ZJH 必需
    int nFaNum = 0;                                                                   // 20261005 ZJH 大品种数
    if (!inFa.readInt(QStringLiteral("FaJobNum"), BvKeyRule::Required, 0, kAlignMaxProducts, &nFaNum, pErr)) return false;   // 20261005 ZJH 必需
    QVector<bool> vecNamed(t.nCount, false);                                          // 20261005 ZJH 品种名是否已由某个小品种映射给过
    for (int i = 0; i < nFaNum; ++i) {                                                // 20261005 ZJH 逐个大品种（FaJob1 起）
        BvXmlIn inF(nullptr, strRel, QString(), ctx.pReport);                         // 20261005 ZJH 大品种读取器
        if (!inFa.subRequired(QStringLiteral("FaJob%1").arg(i + 1), &inF, pErr)) return false;   // 20261005 ZJH 必需
        AlignProductFamily f;                                                         // 20261005 ZJH 一个大品种
        int nChd = 0;                                                                 // 20261005 ZJH 小品种数
        if (!inF.readInt(QStringLiteral("ChdJobNum"), BvKeyRule::Required, 0, kAlignMaxProducts, &nChd, pErr)) return false;   // 20261005 ZJH 必需
        int nLast = 0;                                                                // 20261005 ZJH 上次小品种
        if (!inF.readInt(QStringLiteral("LastChdIndex"), BvKeyRule::Required, 0, std::max(0, nChd - 1), &nLast, pErr)) return false;   // 20261005 ZJH 必需
        f.nLastChild = nLast;                                                         // 20261005 ZJH 写入
        BvXmlIn inC(nullptr, strRel, QString(), ctx.pReport);                         // 20261005 ZJH 小品种列表读取器
        if (!inF.subRequired(QStringLiteral("ChdJobList"), &inC, pErr)) return false;  // 20261005 ZJH 必需
        if (!inF.readString(QStringLiteral("FaJobName"), BvKeyRule::Required, &f.strName, pErr)) return false;   // 20261005 ZJH 必需（与顺序无关：在 ChdJobList 之后找它，C-01）
        int nSkippedBeforeLast = 0;                                                   // 20261029 ZJH 全仓审核 A1-4：跳过的映射里排在 LastChdIndex 前面的条数
        bool bLastSkipped = false;                                                    // 20261029 ZJH LastChdIndex 正指向被跳过的那条
        for (int j = 0; j < nChd; ++j) {                                              // 20261005 ZJH 逐个小品种
            const QString strIdxKey = QStringLiteral("ChdJob%1").arg(j + 1);          // 20261005 ZJH 全局下标键
            if (!inC.exists(strIdxKey)) {                                             // 20261005 ZJH 缺：BV 不查 FindElem 结果直接取「当前元素」，值未定义
                // 20261031 ZJH 报告记一条假缺省，说明这个小品种不建映射
                ctx.pReport->add(BvImportItemKind::FakeDefault, inC.where(strIdxKey),
                                 QCoreApplication::translate("BvImport", "缺失：BV 不查找结果直接读当前元素，映射的品种未定义（X-96），这个小品种不建映射"));
                // 20261029 ZJH 记下它与 LastChdIndex 的相对位置（跳过后剩下的序号要跟着修正）
                if (j < nLast) {
                    ++nSkippedBeforeLast;                                             // 20261029 ZJH 在前面：上次小品种要前移一位
                } else if (j == nLast) {  // 20261031 ZJH 跳过的正是上次小品种那条
                    bLastSkipped = true;                                              // 20261029 ZJH 正是它：上次小品种指向了不存在的映射
                }
                continue;                                                             // 20261005 ZJH 跳过
            }
            int nIdx = 0;                                                             // 20261005 ZJH 全局品种下标
            if (!inC.readInt(strIdxKey, BvKeyRule::Required, 0, std::max(0, t.nCount - 1), &nIdx, pErr)) return false;   // 20261005 ZJH 必须落在品种表里
            if (t.nCount == 0) {                                                      // 20261005 ZJH 品种表为空却有小品种映射
                // 20261031 ZJH 报出出处，说明品种表为空却有映射
                return fail(pErr, QCoreApplication::translate("BvImport", "%1：品种表为空却有小品种映射").arg(inC.where(strIdxKey)));
            }
            QString strName = alignDefaultProductName();                              // 20261005 ZJH 名字（BV 不查结果，缺了值未定义）
            // 20261031 ZJH 读小品种名，缺了按假缺省并记报告
            if (!inC.readString(QStringLiteral("ChdJobName%1").arg(j + 1), BvKeyRule::FakeDefault, &strName, pErr)) return false;
            f.vecChildren.push_back(nIdx);                                            // 20261005 ZJH 小品种下标
            f.lstChildNames << strName;                                               // 20261005 ZJH 小品种名
            if (vecNamed.at(nIdx)) {                                                  // 20261005 ZJH 同一品种被映射两次
                // 20261031 ZJH 报告记一条告警，点名被重复映射的品种
                ctx.pReport->add(BvImportItemKind::Warning, inC.where(strIdxKey),
                                 QCoreApplication::translate("BvImport", "品种 %1 被多个小品种映射，名字取第一个").arg(alignProductFileStem(nIdx)));
            } else {                                                                  // 20261005 ZJH 第一次映射：定名
                vecNamed[nIdx] = true;                                                // 20261005 ZJH 记一下
                t.lstNames[nIdx] = strName;                                           // 20261005 ZJH 品种名 = 小品种名（界面「%03d|%s」用的就是它）
                t.lstFamilyNames[nIdx] = f.strName;                                   // 20261005 ZJH 所属大品种名
            }
        }
        // 20261029 ZJH 全仓审核 A1-4：跳过了映射时 LastChdIndex 按剩下的条目重新编号——前面每跳过一条前移一位；
        // 正指向被跳过的那条时落到它后面第一条剩下的（后面没有就落到最后一条），钳进 [0, 剩下条数 − 1] 并告警。
        // 修前按原序号存：越出剩下的条数时回读自检判越界、整份导入被拒；没越出时静默指向别的小品种
        const int nKept = static_cast<int>(f.vecChildren.size());                     // 20261029 ZJH 剩下的小品种数
        const int nFixedLast = std::clamp(nLast - nSkippedBeforeLast, 0, std::max(0, nKept - 1));   // 20261029 ZJH 修正后的上次小品种
        // 20261029 ZJH 指向的那条被跳过了：告警点名（前移的情形是确定的对应，不告警）
        if (bLastSkipped) {
            // 20261031 ZJH 报告记一条告警，说明上次小品种改指了哪一个
            ctx.pReport->add(BvImportItemKind::Warning, inF.where(QStringLiteral("LastChdIndex")),
                             QCoreApplication::translate("BvImport", "指向的小品种 ChdJob%1 映射缺失，上次小品种改指剩下的第 %2 个").arg(nLast + 1).arg(nFixedLast + 1));
        }
        f.nLastChild = nFixedLast;                                                    // 20261029 ZJH 写入修正后的值
        f.extra = inF.rest();                                                         // 20261005 ZJH 未知键原样
        BvXmlIn::keepRest(&f.extra, QStringLiteral("ChdJobList"), inC);               // 20261005 ZJH 多出来的小品种原样
        t.vecFamilies.push_back(f);                                                   // 20261005 ZJH 收下
    }
    *pOut = t;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

}  // namespace

// 20261031 ZJH 扫一个品种或标定目录下各类模板子目录，登记每个模板的路径与工具类型，返回本目录的记录并追加进全局表
QVector<BvTemplateRef> scanTemplates(Ctx& ctx, const PlatformRow& row, int nIndex, const QString& strDirRel, const QStringList& lstKinds,
                                     QVector<BvTemplateRef>* pTemplates) {
    static const QRegularExpression s_reSlot(QStringLiteral(R"re(^Pos(\d+)_M(\d+)$)re"));   // 20261005 ZJH 模板子目录名 Pos<k>_M<j>
    QVector<BvTemplateRef> vecHere;                                                          // 20261005 ZJH 本目录的记录
    for (int n = 0; n + 1 < lstKinds.size(); n += 2) {                                       // 20261005 ZJH 成对：目录名, 类名
        const QString strKindDir = strDirRel + QLatin1Char('/') + lstKinds.at(n);            // 20261005 ZJH 模板类目录
        const QDir dir(ctx.abs(strKindDir));                                                 // 20261005 ZJH 目录对象
        if (!dir.exists()) {                                                                 // 20261005 ZJH 没有这一类模板
            continue;                                                                        // 20261005 ZJH 下一类
        }
        const QStringList lstSlots = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);   // 20261005 ZJH 子目录（按名排序：记录稳定）
        for (const QString& strSlot : lstSlots) {                                            // 20261005 ZJH 逐个子目录
            const QRegularExpressionMatch m = s_reSlot.match(strSlot);                       // 20261005 ZJH 解析位置与候补号
            const QString strSlotRel = strKindDir + QLatin1Char('/') + strSlot;              // 20261005 ZJH 子目录相对路径
            if (!m.hasMatch()) {                                                             // 20261005 ZJH 不是模板目录
                // 20261031 ZJH 报告记一条告警，说明目录名不合规已跳过
                ctx.pReport->add(BvImportItemKind::Warning, strSlotRel, QCoreApplication::translate("BvImport", "不是 Pos<k>_M<j> 形式的模板目录，跳过"));
                continue;                                                                    // 20261005 ZJH 下一个
            }
            BvTemplateRef ref;                                                               // 20261005 ZJH 一个模板
            ref.strWorkstation = row.wsDir();                                                // 20261005 ZJH 工位
            ref.nProduct = nIndex;                                                           // 20261005 ZJH 品种 / 标定号
            ref.strKind = lstKinds.at(n + 1);                                                // 20261005 ZJH 类名
            ref.nPos = m.captured(1).toInt();                                                // 20261005 ZJH 位置号
            ref.nCandidate = m.captured(2).toInt();                                          // 20261005 ZJH 候补号
            if (ref.nPos >= row.nPosNum || ref.nCandidate >= kAlignTemplateSlotCount) {               // 20261005 ZJH 位置或候补越界：BV 不会用到
                // 20261031 ZJH 报告记一条告警，说明位置或候补号越界已跳过
                ctx.pReport->add(BvImportItemKind::Warning, strSlotRel,
                                 QCoreApplication::translate("BvImport", "位置 %1 / 候补 %2 超出位置数 %3 或候补上限 4，跳过").arg(ref.nPos).arg(ref.nCandidate).arg(row.nPosNum));
                continue;                                                                    // 20261005 ZJH 下一个
            }
            ref.strModelXml = strSlotRel + QStringLiteral("/Model.xml");                     // 20261005 ZJH 工具参数
            const QString strBmpRel = strSlotRel + QStringLiteral("/Model.bmp");             // 20261005 ZJH 训练图
            if (QFileInfo::exists(ctx.abs(strBmpRel))) {                                     // 20261005 ZJH 训练图在
                ref.strModelImage = strBmpRel;                                               // 20261005 ZJH 记路径
            } else {                                                                         // 20261005 ZJH 没有训练图：P1-5 重训不了
                // 20261031 ZJH 报告记一条告警，说明这个模板没有训练图
                ctx.pReport->add(BvImportItemKind::Warning, strSlotRel,
                                 QCoreApplication::translate("BvImport", "没有 Model.bmp：这个模板 P1-5 无法重训"));
            }
            BvXmlNode model;                                                                 // 20261005 ZJH Model.xml 元素树
            bool bExists = false;                                                            // 20261005 ZJH 在不在
            QString strErr;                                                                  // 20261005 ZJH 原因
            if (!bvLoadXmlFile(ctx.abs(ref.strModelXml), &model, &bExists, &strErr) || !bExists) {   // 20261005 ZJH 读不了或不在
                // 20261031 ZJH 报告记一条告警，读不了与不存在分别说明
                ctx.pReport->add(BvImportItemKind::Warning, ref.strModelXml,
                                 bExists ? QCoreApplication::translate("BvImport", "读不了（%1），工具类型未知").arg(strErr)
                                         : QCoreApplication::translate("BvImport", "不存在，工具类型未知"));
            } else {                                                                         // 20261005 ZJH 读到：取 ToolType（根下）
                BvXmlIn inModel(&model, ref.strModelXml, model.strTag, nullptr);            // 20261005 ZJH 读取器（不记报告）
                int nTool = -1;                                                              // 20261005 ZJH 工具类型
                // 20261031 ZJH 读到工具类型才记下
                if (inModel.readInt(QStringLiteral("ToolType"), BvKeyRule::Quiet, INT_MIN, INT_MAX, &nTool, &strErr)) {
                    ref.nToolType = nTool;                                                   // 20261005 ZJH 记下
                }
                if (ref.nToolType < 0) {                                                     // 20261005 ZJH 没读出来
                    // 20261031 ZJH 报告记一条告警，说明工具类型未知
                    ctx.pReport->add(BvImportItemKind::Warning, ref.strModelXml, QCoreApplication::translate("BvImport", "没有可用的 ToolType，工具类型未知"));
                }
            }
            vecHere.push_back(ref);                                                          // 20261005 ZJH 本目录记录
            pTemplates->push_back(ref);                                                      // 20261005 ZJH 全局记录
        }
    }
    return vecHere;   // 20261005 ZJH 返回本目录的记录
}

// 20261031 ZJH 读一个工位的运行数据：品种表、各品种的标定、搜索结果缓存与模板，按需补齐品种数
bool readStoreData(Ctx& ctx, const SystemInfo& sys, const PlatformRow& row, AlignWorkstationConfig* pWs, AlignStoreData* pData,
                   QVector<BvTemplateRef>* pTemplates, QString* pErr) {
    JobTableInfo jt;                                                  // 20261005 ZJH 品种总表
    if (!readJobTable(ctx, row, &jt, pErr)) return false;             // 20261005 ZJH 读（必需）
    CalibTableInfo ct;                                                // 20261005 ZJH 标定总表
    if (!readCalibTable(ctx, row, &ct, pErr)) return false;           // 20261005 ZJH 读（必需）
    const QString strWs = row.wsDir();                                // 20261005 ZJH 工位目录
    const AlignStoreShape shape = pWs->storeShape();                  // 20261005 ZJH 运行数据形状
    if (ct.nCount != jt.nCount) {                                     // 20261005 ZJH 两表数量不等：BV 不补齐（VBA:54929-54932），同号约定被打破
        // 20261031 ZJH 报告记一条告警，说明两表数量不等时的处理
        ctx.pReport->add(BvImportItemKind::Warning, strWs,
                         QCoreApplication::translate("BvImport", "品种 %1 个、标定方案 %2 个，数量不等（S-CFG-16）：按品种号对齐，缺的标定按未标定，多的不导入；不补齐品种数")
                                 .arg(jt.nCount).arg(ct.nCount));
    }
    if (ct.nCurrent != jt.nCurrent) {                                 // 20261005 ZJH 当前号不同步（Q-04）
        // 20261031 ZJH 报告记一条告警，说明当前号以品种为准
        ctx.pReport->add(BvImportItemKind::Warning, strWs,
                         QCoreApplication::translate("BvImport", "当前品种 %1 与当前标定 %2 不同号：Quartz 只存一处当前号，取品种的（S-CFG-16）")
                                 .arg(alignProductFileStem(jt.nCurrent)).arg(alignProductFileStem(ct.nCurrent)));
    }
    AlignProductTable table;                                          // 20261005 ZJH 品种表
    table.nCurrentIndex = jt.nCurrent;                                // 20261005 ZJH 当前品种
    QVector<AlignCalibRecord> vecCalib;                               // 20261005 ZJH 每品种标定
    QVector<AlignSearchData> vecSearch;                               // 20261005 ZJH 每品种 SearchData
    QVector<QVector<int>> vecMaxCand(pWs->nPositionNum, QVector<int>(3, -1));   // 20261005 ZJH 每位置三类（目标 / 对象 / 标定）出现过的最大候补号
    // 20261031 ZJH 品种目录下模板子目录名与类名成对排列
    const QStringList lstJobKinds = {QStringLiteral("TargetModels"), QStringLiteral("Target"), QStringLiteral("ObjectModels"), QStringLiteral("Object"),
                                     QStringLiteral("VirtualObjectModels"), QStringLiteral("VirtualObject"), QStringLiteral("CalibTargetModels"),
                                     QStringLiteral("CalibTarget"), QStringLiteral("InspectModels"), QStringLiteral("Inspect")};   // 20261005 ZJH 品种模板五类
    int nCalibrated = 0;                                              // 20261005 ZJH 已标定的方案数（报告用）
    int nSearchValid = 0;                                             // 20261005 ZJH 有有效结果的 SearchData 数（报告用）
    for (int i = 0; i < jt.nCount; ++i) {                             // 20261005 ZJH 逐个品种，边界 = JobNum
        const QString strStem = alignProductFileStem(i);              // 20261005 ZJH NNN
        const QString strJobDir = strWs + QStringLiteral("/Jobs/") + strStem;   // 20261005 ZJH 品种目录
        AlignProduct p;                                               // 20261005 ZJH 品种
        QStringList lstUnsupported;                                   // 20261005 ZJH 这个品种的不支持项
        if (!readProduct(ctx, *pWs, strJobDir + QStringLiteral("/Job.xml"), &p, &lstUnsupported, pErr)) return false;   // 20261005 ZJH Job.xml（必需）
        p.strName = jt.lstNames.at(i);                                // 20261005 ZJH 品种名（来自总表）
        if (!row.bFaChd && !jt.lstFamilyNames.at(i).isEmpty() && jt.lstFamilyNames.at(i) != p.strName) {   // 20261005 ZJH 单层模式下大品种名另有其名
            p.extra.insert(QStringLiteral("bvFamilyName"), jt.lstFamilyNames.at(i));   // 20261005 ZJH 原样
        }
        if (!readProductCameras(ctx, *pWs, strJobDir + QStringLiteral("/Camera.xml"), &p.vecCameras, pErr)) return false;   // 20261005 ZJH 品种级相机
        const QVector<BvTemplateRef> vecTpl = scanTemplates(ctx, row, i, strJobDir, lstJobKinds, pTemplates);   // 20261005 ZJH 模板
        QJsonArray arrTpl;                                            // 20261005 ZJH 写进品种 extra 的模板记录
        for (const BvTemplateRef& ref : vecTpl) {                     // 20261005 ZJH 逐个
            arrTpl.append(ref.toJson());                              // 20261005 ZJH 追加
            const int nRole = (ref.strKind == QStringLiteral("Target")) ? 0 : (ref.strKind == QStringLiteral("Object") ? 1 : -1);   // 20261005 ZJH 目标 / 对象
            if (nRole >= 0 && ref.nPos < vecMaxCand.size()) {         // 20261005 ZJH 记最大候补号（位置已核过不越界）
                vecMaxCand[ref.nPos][nRole] = std::max(vecMaxCand.at(ref.nPos).at(nRole), ref.nCandidate);   // 20261005 ZJH 取大
            }
        }
        if (!arrTpl.isEmpty()) {                                      // 20261005 ZJH 有模板才写
            p.extra.insert(QStringLiteral("bvTemplates"), arrTpl);    // 20261005 ZJH P1-5 据此重训
        }
        writeUnsupportedCodes(&p.extra, lstUnsupported);              // 20261005 ZJH 不支持项标识（引擎切到这个品种时据此拒绝）
        table.vecProducts.push_back(p);                               // 20261005 ZJH 收下
        // 20261005 ZJH 标定（同号）：有对应的方案才读，没有按未标定
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(shape);  // 20261005 ZJH 缺省：未标定
        if (i < ct.nCount) {                                          // 20261005 ZJH 有同号标定方案
            if (!readCalibRecord(ctx, row, *pWs, i, ct.lstNames.at(i), &rec, pTemplates, pErr)) return false;   // 20261005 ZJH JobCalib.xml（必需）
            for (const QJsonValue& v : rec.extra.value(QStringLiteral("bvTemplates")).toArray()) {   // 20261005 ZJH 标定模板的候补号（只有 M0）
                const int nPos = v.toObject().value(QStringLiteral("pos")).toInt(-1);   // 20261005 ZJH 位置号
                if (nPos >= 0 && nPos < vecMaxCand.size()) {                            // 20261005 ZJH 位置合法
                    vecMaxCand[nPos][2] = std::max(vecMaxCand.at(nPos).at(2), v.toObject().value(QStringLiteral("candidate")).toInt(0));   // 20261005 ZJH 取大
                }
            }
        }
        if (rec.isCalibrated()) {                                     // 20261005 ZJH 已标定
            ++nCalibrated;                                            // 20261005 ZJH 计数
        }
        vecCalib.push_back(rec);                                      // 20261005 ZJH 收下
        AlignSearchData sd = readSearchData(ctx, shape, pWs->options.bEnableMultiTarget, strJobDir + QStringLiteral("/SearchData.xml"));   // 20261005 ZJH SearchData（缓存）；20261006 ZJH 带多目标开关
        bool bAnyValid = false;                                       // 20261005 ZJH 有没有有效槽
        for (const AlignSearchSlot& s : sd.vecTarget) bAnyValid = bAnyValid || s.bValid;   // 20261005 ZJH 目标槽
        for (const AlignSearchSlot& s : sd.vecObject) bAnyValid = bAnyValid || s.bValid;   // 20261005 ZJH 对象槽
        if (bAnyValid) {                                              // 20261005 ZJH 有效
            ++nSearchValid;                                           // 20261005 ZJH 计数
        }
        vecSearch.push_back(sd);                                      // 20261005 ZJH 收下
    }
    if (ct.nCount > jt.nCount) {                                      // 20261005 ZJH 多出来的标定方案：没有对应品种，不导入
        // 20261031 ZJH 报告记一条告警，点名多出来的标定方案号段
        ctx.pReport->add(BvImportItemKind::Warning, strWs + QStringLiteral("/JobCalibs"),
                         QCoreApplication::translate("BvImport", "标定方案 %1..%2 没有对应品种，不导入").arg(alignProductFileStem(jt.nCount)).arg(alignProductFileStem(ct.nCount - 1)));
    }
    // 20261005 ZJH 品种数补齐（S-CFG-08，BV 启动时 ReSetTotalDataInfo 只补不删）：只在两表数量相等、单层模式时做
    const int nTarget = pWs->productCount(sys.sys);                   // 20261005 ZJH 应有品种数
    if (nTarget > jt.nCount) {                                        // 20261005 ZJH 配置调大过
        if (row.bFaChd) {                                             // 20261005 ZJH 大小品种：补齐要先给每个大品种补满小品种，留给引擎启动
            // 20261031 ZJH 报告记一条告警，说明大小品种模式导入时不补齐
            ctx.pReport->add(BvImportItemKind::Warning, strWs,
                             QCoreApplication::translate("BvImport", "大小品种模式：品种 %1 个少于应有的 %2 个，导入不补齐").arg(jt.nCount).arg(nTarget));
        } else if (ct.nCount != jt.nCount) {                          // 20261005 ZJH 两表不等：BV 不补
            // 20261031 ZJH 报告记一条告警，说明两表不等时不补齐
            ctx.pReport->add(BvImportItemKind::Warning, strWs,
                             QCoreApplication::translate("BvImport", "品种与标定数量不等，按 BV 不补齐到 %1 个").arg(nTarget));
        } else {                                                      // 20261005 ZJH 单层、两表相等：补
            table.ensureCount(nTarget, pWs->nPositionNum);            // 20261005 ZJH 追加缺省品种
            for (int i = jt.nCount; i < nTarget; ++i) {               // 20261005 ZJH 对应的标定与 SearchData 也补缺省
                vecCalib.push_back(AlignCalibRecord::makeDefault(shape));   // 20261005 ZJH 未标定
                vecSearch.push_back(AlignSearchData::makeDefault(shape));   // 20261005 ZJH 空缓存
            }
            // 20261031 ZJH 报告记一条缺省，说明补了几个、号段从哪到哪
            ctx.pReport->add(BvImportItemKind::Defaulted, strWs,
                             QCoreApplication::translate("BvImport", "按 nMaxFAJobNums 补齐 %1 个缺省品种与未标定方案（%2..%3，S-CFG-08：只补不删）")
                                     .arg(nTarget - jt.nCount).arg(alignProductFileStem(jt.nCount)).arg(alignProductFileStem(nTarget - 1)));
        }
    }
    if (row.bFaChd) {                                                 // 20261005 ZJH 大小品种：大品种进表
        table.vecFamilies = jt.vecFamilies;                           // 20261005 ZJH 原样
    }
    // 20261005 ZJH 位置映射的候补数：模板目录里出现过的最大候补号（节点名、Quartz 工位名待 P1-5 建工位时填）
    for (AlignPositionConfig& pos : pWs->vecPositions) {              // 20261005 ZJH 逐个位置
        if (pos.nIndex < 0 || pos.nIndex >= vecMaxCand.size()) {      // 20261005 ZJH 防御：位置号越界
            continue;                                                 // 20261005 ZJH 跳过
        }
        pos.target.nCandidateCount = std::max(0, vecMaxCand.at(pos.nIndex).at(0));   // 20261005 ZJH 目标候补数
        pos.object.nCandidateCount = std::max(0, vecMaxCand.at(pos.nIndex).at(1));   // 20261005 ZJH 对象候补数
        pos.calib.nCandidateCount = std::max(0, vecMaxCand.at(pos.nIndex).at(2));    // 20261005 ZJH 标定候补数（只有 M0）
    }
    pData->products = table;   // 20261005 ZJH 品种表
    pData->vecCalib = vecCalib;   // 20261005 ZJH 标定
    pData->vecSearch = vecSearch;   // 20261005 ZJH SearchData
    // 20261031 ZJH 报告记一条已导入，汇总品种数、标定数与有缓存的品种数
    ctx.pReport->add(BvImportItemKind::Imported, strWs,
                     QCoreApplication::translate("BvImport", "品种 %1 个（当前 %2）、标定方案 %3 份（已标定 %4 份）、有搜索结果缓存的品种 %5 个")
                             .arg(table.vecProducts.size()).arg(alignProductFileStem(table.nCurrentIndex)).arg(vecCalib.size()).arg(nCalibrated).arg(nSearchValid));
    return true;   // 20261005 ZJH 成功
}

}  // namespace quartz::align::bvimport
