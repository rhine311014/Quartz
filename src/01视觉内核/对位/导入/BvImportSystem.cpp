// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：导入系统级 Config.xml 与平台表（07 §3、§4）
#include "BvImportInternal.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错与报告在产生处翻译
#include <QDir>               // 路径拼接与规范化
#include <QJsonArray>         // 不支持项标识数组
#include <climits>            // INT_MIN / INT_MAX

namespace quartz::align::bvimport {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

constexpr int kMaxCustomNames = 6;   // 20261005 ZJH Config.xml 的 PlatformCustomName1..6（每系统最多 6 个工位，CTD:1604）

// 20261005 ZJH 平台表里 P1 不支持的开关（非 0 即不支持）：键名、所属期次说明。键原样留在 raw 里（P2+ 接手时直接用）
struct UnsupportedSwitch {
    const char* szKey;    // 20261005 ZJH BV 键名（也是报告标识）
    const char* szWhat;   // 20261005 ZJH 中文说明（经 translate 出报告）
};

// 20261005 ZJH 读一行平台表（UserCustomSet 29 键 / DefaultSet 19 键，键名多两个别名；缺键取结构缺省，07 §4.5 第 3 条）
bool readPlatformRow(Ctx& ctx, BvXmlIn& in, int nInSystem, int nGlobal, PlatformRow* pOut, QString* pErr) {
    PlatformRow row;                     // 20261005 ZJH 从结构缺省起（SPI:21-189）
    row.nInSystem = nInSystem;           // 20261005 ZJH 系统内序号
    row.nGlobal = nGlobal;               // 20261005 ZJH 全局序号（工位目录 WS<g>）
    row.strWhere = in.whereSelf();       // 20261005 ZJH 出处
    int nIgnoredIndex = nInSystem;       // 20261005 ZJH PlatformIndex：配置工具按位置重编号，主程序不用它定位（只登记为已读）
    // 20261031 ZJH 读进 PlatformIndex 只为登记成已读，值本身丢弃，读失败才返回假
    if (!in.readInt(QStringLiteral("PlatformIndex"), BvKeyRule::Quiet, INT_MIN, INT_MAX, &nIgnoredIndex, pErr)) return false;
    if (!in.readString(QStringLiteral("PlatformName"), BvKeyRule::Quiet, &row.strName, pErr)) return false;               // 20261005 ZJH 平台名
    // 20261005 ZJH 拓扑六项：缺键取结构缺省并记报告（XYD、位置 2、相机 1、相机固定、目标不随平台、不分离）
    if (!in.readInt(QStringLiteral("MidPlatformType"), BvKeyRule::Optional, 0, 14, &row.nMidType, pErr)) return false;   // 20261005 ZJH 中间平台 0..14
    if (!in.readInt(QStringLiteral("PosNum"), BvKeyRule::Optional, 1, kAlignMaxPositionNum, &row.nPosNum, pErr)) return false;   // 20261005 ZJH 位置数
    if (!in.readInt(QStringLiteral("CamNum"), BvKeyRule::Optional, 1, kAlignMaxCameraNum, &row.nCamNum, pErr)) return false;     // 20261005 ZJH 相机数
    if (!in.readInt(QStringLiteral("CamPlatformType"), BvKeyRule::Optional, 0, 3, &row.nCamPlatType, pErr)) return false;     // 20261005 ZJH 相机安装 0..3
    if (!in.readBool(QStringLiteral("ShareCamSystem"), BvKeyRule::Optional, &row.bShareCam, pErr)) return false;             // 20261005 ZJH 共享相机
    if (!in.readInt(QStringLiteral("AlignerTargetMoveType"), BvKeyRule::Optional, 0, 1, &row.nTargetMove, pErr)) return false;   // 20261005 ZJH 目标随平台
    if (!in.readBool(QStringLiteral("TargetObjectCamSeparate"), BvKeyRule::Optional, &row.bSeparate, pErr)) return false;    // 20261005 ZJH 分离
    if (!in.readBool(QStringLiteral("EnableMultiCalibExtension"), BvKeyRule::Optional, &row.bExtEnable, pErr)) return false;  // 20261005 ZJH 多标定扩展
    if (!in.readInt(QStringLiteral("MultiCalibExtensionMaxNum"), BvKeyRule::Optional, 0, kAlignMaxCalibExtension, &row.nExtNum, pErr)) return false;   // 20261005 ZJH 扩展数
    if (!in.readBool(QStringLiteral("EnableProductFaChd"), BvKeyRule::Optional, &row.bFaChd, pErr)) return false;           // 20261005 ZJH 大小品种
    row.bMultiComm = in.peekInt(QStringLiteral("EnableMultiComm"), 0) != 0;   // 20261005 ZJH 第二通信口（只看不登记：原值留在 raw 里）
    row.bShareComm = in.peekInt(QStringLiteral("ShareCommEnable"), 0) != 0;   // 20261005 ZJH 共享通信口（只看不登记：通道合并时按它分组）
    row.nShareCommIndex = in.peekInt(QStringLiteral("ShareCommIndex"), -1);   // 20261005 ZJH 共享组编号（结构缺省 −1）
    // 20261005 ZJH 组合约束（S-CFG-09，配置工具「设置」按钮的校验 CTD:612-670）：主程序加载时不查，但组合不对 BV 本身也跑不对，导入时点名
    if (row.nPosNum < row.nCamNum) {   // 20261005 ZJH 位置数不能少于相机数
        // 20261031 ZJH 报出位置数少于相机数，带上出处与两个数
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 平台表组合约束不满足（S-CFG-09）：%1 位置数 %2 少于相机数 %3")
                              .arg(row.strWhere).arg(row.nPosNum).arg(row.nCamNum));
    }
    if (row.bSeparate && (row.nCamNum < 2 || row.nPosNum < 4 || (row.nPosNum % 2) != 0)) {   // 20261005 ZJH 分离：相机 ≥2、位置 4,6,…,16
        // 20261031 ZJH 报出分离时相机数或位置数不合规，带上当前相机数与位置数
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 平台表组合约束不满足（S-CFG-09）：%1 目标 / 对象分离时要求相机数 ≥ 2、位置数为 4、6、…、16，当前相机 %2、位置 %3")
                              .arg(row.strWhere).arg(row.nCamNum).arg(row.nPosNum));
    }
    if (!row.bSeparate && row.nPosNum > 8) {   // 20261005 ZJH 不分离：位置 ≤ 8（C-06）
        // 20261031 ZJH 报出不分离时位置数超过 8
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 平台表组合约束不满足（S-CFG-09）：%1 目标 / 对象不分离时位置数不能超过 8，当前 %2")
                              .arg(row.strWhere).arg(row.nPosNum));
    }
    if (row.bExtEnable && row.nExtNum < 1) {   // 20261005 ZJH 启用扩展时扩展数 1..3
        // 20261031 ZJH 报出启用了多标定扩展却没给扩展数
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 平台表组合约束不满足（S-CFG-09）：%1 启用多标定扩展时扩展数应为 1..3，当前 %2")
                              .arg(row.strWhere).arg(row.nExtNum));
    }
    row.raw = in.rest();   // 20261005 ZJH 其余键原样（共享通信、拾取相机、显示方式、单品种加载…）
    // 20261005 ZJH P1 不支持的开关（非 0）：拾取 P3、点胶 P4、第二通信口与联得定制 P7（10 章 §1.1）
    static const UnsupportedSwitch s_arrSwitches[] = {
        // 20261031 ZJH 每项是一个 BV 键名与报告说明，开着即报不支持
        {"PlatformPick", QT_TRANSLATE_NOOP("BvImport", "拾取工位（P3）")},
        {"EnableGlue", QT_TRANSLATE_NOOP("BvImport", "点胶工位（P4）")},
        {"EnableMultiComm", QT_TRANSLATE_NOOP("BvImport", "第二通信口（P7）")},
        {"EnableCommCustomization", QT_TRANSLATE_NOOP("BvImport", "联得定制通信流程（P7）")},
    };
    for (const UnsupportedSwitch& sw : s_arrSwitches) {                        // 20261005 ZJH 逐个开关
        const QString strKey = QString::fromLatin1(sw.szKey);                  // 20261005 ZJH 键名
        if (in.peekInt(strKey, 0) != 0) {                                      // 20261005 ZJH 开着
            // 20261031 ZJH 开关非 0：报告点名不支持，并把键名记进本行的不支持标识
            flagUnsupported(ctx, in.where(strKey), strKey,
                            QCoreApplication::translate("BvImport", "%1已启用，暂不支持").arg(QCoreApplication::translate("BvImport", sw.szWhat)),
                            &row.lstUnsupported);
        }
    }
    // 20261006 ZJH P2-2b 评审 M7（主会话裁定放开）：系统级 TargetInDifferentComputer / ObjectInDifferentComputer 只在界面层用（分机靶标标定对话框的
    // 发送 / 获取按钮），BV 运行时不读——跨 PC 目标走工位级的 TargetInfoCommunicationModeInDifferentPC（已执行）。这里只标记、原值照导（peekInt 不登记，
    // 键原样留在平台表原值里），引擎照常起
    static const UnsupportedSwitch s_arrMarkedSwitches[] = {
        // 20261031 ZJH 目标端、对象端在另一台电脑两个开关，开着只标记不报不支持
        {"TargetInDifferentComputer", QT_TRANSLATE_NOOP("BvImport", "目标端在另一台电脑")},
        {"ObjectInDifferentComputer", QT_TRANSLATE_NOOP("BvImport", "对象端在另一台电脑")},
    };
    for (const UnsupportedSwitch& sw : s_arrMarkedSwitches) {                  // 20261006 ZJH 逐个开关
        const QString strKey = QString::fromLatin1(sw.szKey);                  // 20261006 ZJH 键名
        if (in.peekInt(strKey, 0) != 0) {                                      // 20261006 ZJH 开着才标记
            // 20261031 ZJH 开关非 0：只记一条已保留不执行，引擎照常起
            flagMarked(ctx, in.where(strKey), strKey,
                       QCoreApplication::translate("BvImport", "%1已启用：BV 运行时不读这个开关（只界面层的分机靶标标定用），原值照导；"
                                                   "分机靶标标定的发送 / 获取按钮归 P2-5 / P3")
                           .arg(QCoreApplication::translate("BvImport", sw.szWhat)));
        }
    }
    // 20261006 ZJH P2-2a：多标定扩展已接进引擎（S-SNP-13、S-PIX-04 扩展部分），不再报不支持；结果槽数按扩展数算（S-CFG-15）
    if (row.nMidType != 0) {   // 20261005 ZJH 中间平台不是 XYD（UVW 等归 P6）
        // 20261031 ZJH 中间平台不是 XYD：报告点名不支持并记标识
        flagUnsupported(ctx, in.where(QStringLiteral("MidPlatformType")), QStringLiteral("MidPlatformType"),
                        QCoreApplication::translate("BvImport", "中间平台类型 %1 不是 XYD，Quartz 现只支持 XYD（P6）").arg(row.nMidType), &row.lstUnsupported);
    }
    if (row.nCamPlatType != 0) {   // 20261005 ZJH 相机随轴（SepX / SepXY / ShareX 归 P6）
        // 20261031 ZJH 相机不是独立固定安装：报告点名不支持并记标识
        flagUnsupported(ctx, in.where(QStringLiteral("CamPlatformType")), QStringLiteral("CamPlatformType"),
                        QCoreApplication::translate("BvImport", "相机安装方式 %1 不是独立固定，Quartz 现只支持独立固定（P6）").arg(row.nCamPlatType), &row.lstUnsupported);
    }
    if (row.bFaChd) {   // 20261005 ZJH 大小品种：数据结构照导，按 nMaxFAJobNums 补齐留给引擎启动（导入不补）
        // 20261031 ZJH 记一条已保留不执行，提示品种补齐不在导入时做
        flagMarked(ctx, in.where(QStringLiteral("EnableProductFaChd")), QStringLiteral("EnableProductFaChd"),
                   QCoreApplication::translate("BvImport", "大小品种已启用：品种表与大品种照导，按 nMaxFAJobNums × MaxChildJobNums 补齐不在导入时做"));
    }
    *pOut = row;   // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH BV 内置的 M2 定制表（07 §4.5 第 1 条，SC:1061-1209）：1 个系统、1 个平台，XYD/XYD、相机 1、位置 2、目标随平台
PlatformRow builtinM2Row() {
    PlatformRow row;                 // 20261005 ZJH 从结构缺省起
    row.nInSystem = 0;               // 20261005 ZJH 唯一的平台
    row.nGlobal = 0;                 // 20261005 ZJH WS0
    row.nTargetMove = 1;             // 20261005 ZJH M2 定制：目标随平台（与结构缺省 0 不同，这正是「三套缺省」之一）
    row.strWhere = QStringLiteral("(BV M2)");   // 20261005 ZJH 出处：内置表
    return row;                      // 20261005 ZJH 返回
}

}  // namespace

// 20261031 ZJH 把相对 VSConfig 根的路径拼成规范化后的绝对路径
QString Ctx::abs(const QString& strRel) const {
    return QDir::cleanPath(strRoot + QLatin1Char('/') + strRel);   // 20261005 ZJH 返回 root/rel
}

// 20261031 ZJH 报告记一条不支持，并把标识去重追加进调用方的标识表（表可空）
void flagUnsupported(Ctx& ctx, const QString& strWhere, const QString& strCode, const QString& strMessage, QStringList* pCodes) {
    ctx.pReport->add(BvImportItemKind::Unsupported, strWhere, strMessage, strCode);   // 20261005 ZJH 报告点名
    if (pCodes != nullptr && !pCodes->contains(strCode)) {                             // 20261005 ZJH 标识去重
        pCodes->push_back(strCode);                                                    // 20261005 ZJH 追加标识
    }
}

// 20261031 ZJH 报告记一条已原样保留、暂不执行
void flagMarked(Ctx& ctx, const QString& strWhere, const QString& strCode, const QString& strMessage) {
    ctx.pReport->add(BvImportItemKind::Marked, strWhere, strMessage, strCode);   // 20261005 ZJH 报告记一条
}

// 20261031 ZJH 把不支持标识数组写进 extra 的 bvUnsupported 键，空表不写
void writeUnsupportedCodes(QJsonObject* pExtra, const QStringList& lstCodes) {
    if (lstCodes.isEmpty()) {   // 20261005 ZJH 没有不支持项：不写（免得每层 extra 都多一个空数组）
        return;                 // 20261005 ZJH 直接返回
    }
    pExtra->insert(QStringLiteral("bvUnsupported"), QJsonArray::fromStringList(lstCodes));   // 20261005 ZJH 写标识数组
}

// 20261031 ZJH 读系统级 Config.xml：通信倍率、发送延时、品种数、检查模式、工位显示名，其余键原样留存
bool readSystemConfig(Ctx& ctx, SystemInfo* pOut, QString* pErr) {
    const QString strRel = QStringLiteral("Config.xml");     // 20261005 ZJH 系统级文件
    BvXmlNode root;                                          // 20261005 ZJH 元素树
    bool bExists = false;                                    // 20261005 ZJH 文件在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;   // 20261005 ZJH 坏文件：报错（BV 会补写缺省，X-15 同理不照抄）
    if (!bExists) {                                          // 20261005 ZJH 没有 Config.xml：不是 BV 的 VSConfig 目录
        // 20261031 ZJH 报出这个目录不是 BV 的 VSConfig
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 下没有 Config.xml，不是 BetterVision 的 VSConfig 目录").arg(ctx.strRoot));
    }
    if (root.strTag != QStringLiteral("Config")) {           // 20261005 ZJH 根元素不对
        // 20261031 ZJH 报出根元素名不对
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：根元素是 %2，应为 Config").arg(strRel, root.strTag));
    }
    BvXmlIn in(&root, strRel, QStringLiteral("Config"), ctx.pReport);   // 20261005 ZJH 读取器
    SystemInfo s;                                                        // 20261005 ZJH 结果（结构缺省起，SOC:135-270）
    // 20261005 ZJH 当前系统号（越界的处理在平台表里：BV 访问函数静默改 0）
    if (!in.readInt(QStringLiteral("CurSystemIndex"), BvKeyRule::Optional, INT_MIN, INT_MAX, &s.nCurSystem, pErr)) return false;
    // 20261005 ZJH 通信倍率（缺省 4 / 5，现场 3 / 3）：UsePlatformComm=0 的工位用它们（S-REG-09）。缺键时 BV 用结构缺省并补写 Config.xml
    if (!in.readInt(QStringLiteral("CommXYUnitExp"), BvKeyRule::Optional, -kAlignMaxUnitExp, kAlignMaxUnitExp, &s.sys.unitExp.nXY, pErr)) return false;
    // 20261031 ZJH 角度方向的通信倍率，范围同上
    if (!in.readInt(QStringLiteral("CommDUnitExp"), BvKeyRule::Optional, -kAlignMaxUnitExp, kAlignMaxUnitExp, &s.sys.unitExp.nD, pErr)) return false;
    // 20261005 ZJH 发送延时（缺键 BV 显式给 0）：是否「不支持」看工位生效值，在工位那里判
    if (!in.readInt(QStringLiteral("CommDelay"), BvKeyRule::Optional, 0, 600000, &s.sys.nCommDelayMs, pErr)) return false;
    // 20261005 ZJH 品种数两项（S-CFG-08；缺键 BV 给 MAXFaJobNums=10 / MAXChildJobNums=5）
    if (!in.readInt(QStringLiteral("nMaxFAJobNums"), BvKeyRule::Optional, 0, 9999, &s.sys.nMaxFaJobNums, pErr)) return false;
    // 20261031 ZJH 每个大品种下的小品种数上限
    if (!in.readInt(QStringLiteral("MaxChildJobNums"), BvKeyRule::Optional, 0, 9999, &s.sys.nMaxChildJobNums, pErr)) return false;
    // 20261005 ZJH CheckModeOnly（C-10、S-CFG-07）：键在即视为真（BV 读到后丢弃读值、强制 TRUE，SOC:872-876），缺键保持假
    if (in.find(QStringLiteral("CheckModeOnly")) != nullptr) {   // 20261005 ZJH 键在（值是多少都不看）
        s.sys.bCheckModeOnly = true;                             // 20261005 ZJH 强制为真
        // 20261031 ZJH 报告记一条已导入，说明键在即为真及阈值过大的风险
        ctx.pReport->add(BvImportItemKind::Imported, in.where(QStringLiteral("CheckModeOnly")),
                         QCoreApplication::translate("BvImport", "CheckModeOnly 键存在，按 BV 一律视为真（C-10）：引擎做尺寸复核时强制检查模式与目标 / 对象距离检查（S-IN-04）；"
                                                     "注意现场阈值若是 200 mm 之类的大值，复核形同虚设，迁移时宜收紧并重新示教（QU-08）"));   // 20261006 ZJH P2-2b：引擎已执行尺寸复核，改说明
    } else {                                                     // 20261005 ZJH 缺键：保持假
        // 20261031 ZJH 报告记一条告警，提醒 BV 下次启动会补写成真
        ctx.pReport->add(BvImportItemKind::Warning, in.where(QStringLiteral("CheckModeOnly")),
                         QCoreApplication::translate("BvImport", "CheckModeOnly 缺失，按 BV 视为假；注意 BV 首次启动补写 Config.xml 时会写成 1，下次启动即为真"));
    }
    // 20261007 ZJH P2-5b Change2um（SystemOptionConfig 第 21 项，结构缺省 0；BOOL 非 0 即真）：品种界面精度与补偿按 μm 显示（07 §8.4、UI-17）
    if (!in.readBool(QStringLiteral("Change2um"), BvKeyRule::Quiet, &s.sys.bChange2um, pErr)) return false;
    // 20261005 ZJH 工位显示名：启用自定义名时取 PlatformCustomName<j+1>（缺省「工位 n」）
    if (!in.readBool(QStringLiteral("PlatformCustomNameEnable"), BvKeyRule::Quiet, &s.bCustomNameEnable, pErr)) return false;
    for (int i = 0; i < kMaxCustomNames; ++i) {                                  // 20261005 ZJH 6 个自定义名，边界 = 每系统工位上限
        QString strName = QStringLiteral("工位%1").arg(i + 1);                    // 20261005 ZJH BV 缺省名（数据，不是界面文字） // i18n: skip
        if (!in.readString(QStringLiteral("PlatformCustomName%1").arg(i + 1), BvKeyRule::Quiet, &strName, pErr)) return false;   // 20261005 ZJH 读名字
        s.lstCustomNames << strName;                                             // 20261005 ZJH 收下
    }
    // 20261005 ZJH 管理员口令哈希不导入（QU-09：沿用 Quartz 用户体系；也免得哈希进方案文件）；旧授权键 BV 自己都不读（07 §3.4）
    // 20261005 ZJH find 会把键登记为已读，rest 里就不再出现：这就是「丢掉」
    const bool bHasCode1 = in.find(QStringLiteral("Code")) != nullptr;    // 20261005 ZJH 口令哈希 1（登记即丢掉）
    const bool bHasCode2 = in.find(QStringLiteral("Code2")) != nullptr;   // 20261005 ZJH 口令哈希 2（两个都要登记，分两句免得短路）
    const bool bDroppedCode = bHasCode1 || bHasCode2;                     // 20261005 ZJH 有没有丢掉口令哈希
    const char* const aszLicenseKeys[] = {"ExpireDate", "RegisterID", "RestDate", "RestSecond", "LastRunDate"};   // 20261005 ZJH 死代码里的旧授权键
    for (const char* szKey : aszLicenseKeys) {                                   // 20261005 ZJH 逐个
        in.find(QString::fromLatin1(szKey));                                     // 20261005 ZJH 登记为已读（忽略，07 §3.4「导入旧文件时忽略即可」）
    }
    if (bDroppedCode) {   // 20261005 ZJH 说明为什么口令没导入
        // 20261031 ZJH 报告记一条，说明口令哈希为何没导入
        ctx.pReport->add(BvImportItemKind::Imported, in.whereSelf(),
                         QCoreApplication::translate("BvImport", "管理员口令哈希 Code / Code2 不导入（QU-09：沿用 Quartz 用户体系）"));
    }
    s.sys.extra.insert(QStringLiteral("bvConfig"), in.rest());   // 20261005 ZJH 其余键原样（界面、光源、资源监视、CommTimeOut 等，QZ-13 保留原值）
    *pOut = s;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261031 ZJH 读平台表：先用户表，再默认表，都没有就用 BV 内置 M2 表，输出当前系统的各平台行
bool readPlatformTable(Ctx& ctx, const SystemInfo& sys, QVector<PlatformRow>* pOut, QString* pErr) {
    QVector<PlatformRow> vecRows;   // 20261005 ZJH 结果
    // 20261005 ZJH ① 用户表 UserCustomPlatformInfo.xml（配置工具写，主程序以它为准，07 §4.5 第 3 条）
    {
        const QString strRel = QStringLiteral("UserCustomPlatformInfo.xml");   // 20261005 ZJH 文件
        BvXmlNode root;                                                        // 20261005 ZJH 元素树
        bool bExists = false;                                                  // 20261005 ZJH 在不在
        if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;   // 20261005 ZJH 坏文件：报错（BV 会静默改用内置表，站点拓扑全变，不照抄）
        // 20261031 ZJH 用户表存在、根元素对、且有 SystemNum 才按用户表读
        if (bExists && root.strTag == QStringLiteral("UserCustomSet") && root.firstChild(QStringLiteral("SystemNum")) != nullptr) {
            BvXmlIn in(&root, strRel, QStringLiteral("UserCustomSet"), ctx.pReport);   // 20261005 ZJH 读取器
            int nSystemNum = 1;                                                        // 20261005 ZJH 系统数
            if (!in.readInt(QStringLiteral("SystemNum"), BvKeyRule::Required, 1, 64, &nSystemNum, pErr)) return false;   // 20261005 ZJH 1..64
            int nCur = sys.nCurSystem;                                                 // 20261005 ZJH 当前系统
            if (nCur < 0 || nCur >= nSystemNum) {                                      // 20261005 ZJH 越界：BV 访问函数静默改为 0（SC:2462-2482）
                // 20261031 ZJH 报告记一条缺省，说明当前系统号越界已改用系统 0
                ctx.pReport->add(BvImportItemKind::Defaulted, QStringLiteral("Config.xml#Config/CurSystemIndex"),
                                 QCoreApplication::translate("BvImport", "CurSystemIndex = %1 超出系统数 %2，按 BV 改用系统 0").arg(nCur).arg(nSystemNum));
                nCur = 0;                                                              // 20261005 ZJH 用系统 0
            }
            if (nSystemNum > 1) {   // 20261005 ZJH 多系统（Q-08）：只导入当前系统
                // 20261031 ZJH 报告记一条已保留，说明只导入当前系统
                flagMarked(ctx, in.where(QStringLiteral("SystemNum")), QStringLiteral("SystemNum"),
                           QCoreApplication::translate("BvImport", "平台表有 %1 个系统，只导入当前系统 %2（Q-08）").arg(nSystemNum).arg(nCur));
            }
            int nOffset = 0;                                                           // 20261005 ZJH 当前系统的全局偏移 off_s = Σ_{k<s} n_k
            for (int s = 0; s < nCur; ++s) {                                           // 20261005 ZJH 前面各系统的平台数之和
                int nNum = 1;                                                          // 20261005 ZJH 缺 Sys<s> / PlatformNum 时 BV 用结构缺省 1
                const BvXmlNode* pSys = root.firstChild(QStringLiteral("Sys%1").arg(s));   // 20261005 ZJH 第 s 个系统
                if (pSys != nullptr) {                                                 // 20261005 ZJH 在：读它的平台数
                    BvXmlIn inSys(pSys, strRel, in.pathOf(QStringLiteral("Sys%1").arg(s)), ctx.pReport);   // 20261005 ZJH 读取器
                    // 20261031 ZJH 读该系统的平台数，缺键静默用 1
                    if (!inSys.readInt(QStringLiteral("PlatformNum"), BvKeyRule::Quiet, 0, kAlignMaxWorkstations, &nNum, pErr)) return false;
                }
                nOffset += nNum;                                                       // 20261005 ZJH 累加
            }
            BvXmlIn inCur(nullptr, strRel, QString(), ctx.pReport);                    // 20261005 ZJH 当前系统的读取器（下面赋值）
            if (!in.subRequired(QStringLiteral("Sys%1").arg(nCur), &inCur, pErr)) return false;   // 20261005 ZJH 当前系统必须在（缺了 BV 一个工位都没有）
            int nPlatformNum = 1;                                                      // 20261005 ZJH 当前系统的平台数（结构缺省 1）
            // 20261031 ZJH 读当前系统的平台数，缺键按 1 并记报告
            if (!inCur.readInt(QStringLiteral("PlatformNum"), BvKeyRule::Optional, 1, kAlignMaxWorkstations, &nPlatformNum, pErr)) return false;
            for (int j = 0; j < nPlatformNum; ++j) {                                   // 20261005 ZJH 逐个平台，边界 = 平台数
                BvXmlIn inRow(nullptr, strRel, QString(), ctx.pReport);                // 20261005 ZJH 平台行读取器
                // 20261005 ZJH 缺 Platform<j>：BV 跳过它不入表、后面的工位整体错位（缺陷），拒绝导入
                if (!inCur.subRequired(QStringLiteral("Platform%1").arg(j), &inRow, pErr)) return false;
                PlatformRow row;                                                       // 20261005 ZJH 一行
                if (!readPlatformRow(ctx, inRow, j, nOffset + j, &row, pErr)) return false;   // 20261005 ZJH 读
                vecRows.push_back(row);                                                // 20261005 ZJH 收下
            }
            *pOut = vecRows;   // 20261005 ZJH 输出
            return true;       // 20261005 ZJH 用户表读完
        }
        if (bExists) {   // 20261005 ZJH 文件在但根元素不对 / 没有 SystemNum：BV 保留内置表（07 §4.5），照做并告警
            // 20261031 ZJH 报告记一条告警，说明用户表不可用、改走默认表
            ctx.pReport->add(BvImportItemKind::Warning, strRel,
                             QCoreApplication::translate("BvImport", "根元素不是 UserCustomSet 或缺 SystemNum，BV 不用它；改用默认平台表"));
        }
    }
    // 20261005 ZJH ② 默认表 DefaultPlatformInfo.xml（主程序每次启动由内置 M2 表写出，内容就是内置表）
    {
        const QString strRel = QStringLiteral("DefaultPlatformInfo.xml");      // 20261005 ZJH 文件
        BvXmlNode root;                                                        // 20261005 ZJH 元素树
        bool bExists = false;                                                  // 20261005 ZJH 在不在
        if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;   // 20261005 ZJH 坏文件报错
        if (bExists && root.strTag == QStringLiteral("DefaultSet")) {          // 20261005 ZJH 旧格式 DefaultSet（只有系统 0）
            BvXmlIn in(&root, strRel, QStringLiteral("DefaultSet"), ctx.pReport);   // 20261005 ZJH 读取器
            int nPlatformNum = 1;                                              // 20261005 ZJH 平台数
            // 20261031 ZJH 读平台数，缺键按 1 并记报告
            if (!in.readInt(QStringLiteral("PlatformNum"), BvKeyRule::Optional, 1, kAlignMaxWorkstations, &nPlatformNum, pErr)) return false;
            for (int j = 0; j < nPlatformNum; ++j) {                           // 20261005 ZJH 逐个平台
                BvXmlIn inRow(nullptr, strRel, QString(), ctx.pReport);        // 20261005 ZJH 平台行读取器
                if (!in.subRequired(QStringLiteral("Platform%1").arg(j), &inRow, pErr)) return false;   // 20261005 ZJH 必须在
                PlatformRow row;                                               // 20261005 ZJH 一行
                if (!readPlatformRow(ctx, inRow, j, j, &row, pErr)) return false;   // 20261005 ZJH 读（DefaultSet 只写系统 0，偏移 0）
                vecRows.push_back(row);                                        // 20261005 ZJH 收下
            }
            // 20261031 ZJH 报告记一条缺省，说明平台表取自默认表
            ctx.pReport->add(BvImportItemKind::Defaulted, strRel,
                             QCoreApplication::translate("BvImport", "没有可用的 UserCustomPlatformInfo.xml，平台表取 DefaultPlatformInfo.xml（= BV 内置 M2 定制表，07 §4.5）"));
            *pOut = vecRows;   // 20261005 ZJH 输出
            return true;       // 20261005 ZJH 默认表读完
        }
    }
    // 20261005 ZJH ③ 两份都没有：BV 用内置 M2 定制表
    vecRows.push_back(builtinM2Row());   // 20261005 ZJH 一个工位
    // 20261031 ZJH 报告记一条缺省，说明用的是内置 M2 表
    ctx.pReport->add(BvImportItemKind::Defaulted, QString(),
                     QCoreApplication::translate("BvImport", "没有平台表文件，按 BV 内置 M2 定制表：1 个工位 XYD、相机 1、位置 2、目标随平台（07 §4.5）"));
    *pOut = vecRows;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

}  // namespace quartz::align::bvimport
