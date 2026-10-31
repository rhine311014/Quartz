// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：方案 align 段的解析、写出与装配期检查（段的形状与规矩见 AlignConfig.h）
#include "AlignConfig.h"
#include "AlignJsonUtil.h"    // AlignJsonIn：带路径的严格读取与未知键记账
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译
#include <QJsonArray>         // 工位与位置数组
#include <algorithm>          // std::max：品种数至少按 1 计

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

// 20261005 ZJH 地址类整数的上限（PLC 字地址；百万级已远超任何现场 PLC 的数据区）
constexpr int kMaxRegAddress = 9999999;
// 20261005 ZJH 单次读写字数上限（BV 缺省 200；给到 9999 足够任何协议）
constexpr int kMaxRegsPerRequest = 9999;
// 20261005 ZJH 发送延时上限（ms）：10 分钟，再大必是单位写错
constexpr int kMaxDelayMs = 600000;
// 20261005 ZJH 工位标识最长字符数（它也是目录名）
constexpr int kMaxWorkstationNameLength = 64;

// 20261005 ZJH 工位标识能不能当目录名：非空、不含 Windows 文件名禁用字符与控制字符、首尾不带空白；另外——
//   · 不以「.」开头（含 . / ..）：recipes/align/ 下以「.」开头的名字留给 BV 导入的旁路、备份与对换日志；
//   · 不以「.」结尾：Windows 会悄悄去掉末尾的点，目录名对不上；
//   · 不以 .old / .staging 结尾（不分大小写）：那是整套写对换时的旁路目录名，工位「WS0.old」会被工位 WS0 的中断恢复当成自己的旧整套收养；
//   · 不是 Windows 设备保留名（CON、PRN、AUX、NUL、COM1..9、LPT1..9，带不带扩展名都算）：建不出这样的目录
bool isValidDirName(const QString& strName) {
    if (strName.isEmpty() || strName.size() > kMaxWorkstationNameLength) {   // 20261005 ZJH 空或过长
        return false;                                                        // 20261005 ZJH 不合法
    }
    if (strName.startsWith(QLatin1Char('.')) || strName.endsWith(QLatin1Char('.'))) {   // 20261005 ZJH 点开头（含 . / ..）或点结尾
        return false;                                                                    // 20261005 ZJH 不合法
    }
    if (strName.trimmed() != strName) {   // 20261005 ZJH 首尾空白在 Windows 上会被悄悄去掉，目录名对不上
        return false;                     // 20261005 ZJH 不合法
    }
    for (const QChar ch : strName) {                                           // 20261005 ZJH 逐字符查
        if (ch.unicode() < 0x20 || QStringLiteral("\\/:*?\"<>|").contains(ch)) {   // 20261005 ZJH 控制字符或禁用字符
            return false;                                                      // 20261005 ZJH 不合法
        }
    }
    // 20261031 ZJH 名字以 .old 或 .staging 结尾（不分大小写）
    if (strName.endsWith(QStringLiteral(".old"), Qt::CaseInsensitive) ||
        strName.endsWith(QStringLiteral(".staging"), Qt::CaseInsensitive)) {   // 20261005 ZJH 整套写的旁路后缀：会与别的工位的旁路目录撞名
        return false;                                                         // 20261005 ZJH 不合法
    }
    const QString strBase = strName.section(QLatin1Char('.'), 0, 0).toUpper();   // 20261005 ZJH 第一个点之前的部分（NUL.txt 同样是设备名）
    static const QStringList s_lstReserved = {QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL")};   // 20261005 ZJH 固定设备名
    if (s_lstReserved.contains(strBase)) {                                    // 20261005 ZJH 命中固定设备名
        return false;                                                         // 20261005 ZJH 不合法
    }
    // 20261031 ZJH COM1 到 COM9、LPT1 到 LPT9 这类带号的设备名
    if (strBase.size() == 4 && (strBase.startsWith(QStringLiteral("COM")) || strBase.startsWith(QStringLiteral("LPT"))) &&
        strBase.at(3) >= QLatin1Char('1') && strBase.at(3) <= QLatin1Char('9')) {   // 20261005 ZJH COM1..9 / LPT1..9
        return false;                                                         // 20261005 ZJH 不合法
    }
    return true;   // 20261005 ZJH 合法
}

// 20261005 ZJH 读轴方向：平台轴只认 +1 / −1（2 = 不动只用于相机轴与贴合轴，07 §5.3）
bool readDir(AlignJsonIn& in, const char* szKey, int* pnOut, QString* pErr) {
    int nValue = *pnOut;                                         // 20261005 ZJH 缺键保留缺省
    if (!in.optInt(szKey, &nValue, -1, 2, pErr)) {               // 20261005 ZJH 先按 BV 方向编码的取值范围读
        return false;                                            // 20261005 ZJH 类型不对
    }
    if (nValue != 1 && nValue != -1) {                           // 20261005 ZJH 0 无意义、2 不适用于平台轴
        // 20261031 ZJH 报出路径与读到的值
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1 只认 +1 / -1（平台轴不能是「不动」），当前 %2")
                              .arg(in.pathOf(QString::fromLatin1(szKey))).arg(nValue));
    }
    *pnOut = nValue;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

// 20261005 ZJH 读平台本体 / 中间平台。bWithCam：是否带相机安装方式（只有 platform 带）
bool readPlatform(const QJsonObject& o, const QString& strPath, bool bWithCam, PlatformParam* pOut, QJsonObject* pExtra,
                  QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    PlatformParam p;              // 20261005 ZJH 从结构缺省起（X=+1、Y=−1、D=−1、直驱、固定型、L=100，S-CFG-10）
    if (!in.optEnum("type", &p.eType, 0, 14, pErr)) return false;                                     // 20261005 ZJH PlatformType 0..14
    if (!readDir(in, "dirX", &p.sign.nX, pErr)) return false;                                         // 20261005 ZJH XCType
    if (!readDir(in, "dirY", &p.sign.nY, pErr)) return false;                                         // 20261005 ZJH YCType
    if (!readDir(in, "dirD", &p.sign.nD, pErr)) return false;                                         // 20261005 ZJH DCType
    if (!in.optEnum("dDrive", &p.eDDrive, 0, 1, pErr)) return false;                                  // 20261005 ZJH DDType：0 直驱 / 1 直线
    if (!in.optEnum("dLine", &p.eDLine, 0, 1, pErr)) return false;                                    // 20261005 ZJH DDLineType：0 固定 / 1 滑动
    if (!in.optDoubleRange("rLength", &p.dRotationLength, 0.0, 1.0e6, pErr)) return false;            // 20261005 ZJH RLength（mm，≤ε 时不换算）
    if (bWithCam) {                                                                                   // 20261005 ZJH 只有平台本体带相机安装方式
        if (!in.optEnum("camPlatformType", &p.eCam, 0, 3, pErr)) return false;                        // 20261005 ZJH CamPlatformType 0..3
    }
    *pOut = p;              // 20261005 ZJH 全部合法才输出
    *pExtra = in.extra();   // 20261005 ZJH 未知键
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写平台本体 / 中间平台
QJsonObject platformJson(const PlatformParam& p, bool bWithCam, const QJsonObject& extra) {
    QJsonObject o = extra;                                               // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("type"), static_cast<int>(p.eType));         // 20261005 ZJH 平台类型
    o.insert(QStringLiteral("dirX"), p.sign.nX);                         // 20261005 ZJH X 方向
    o.insert(QStringLiteral("dirY"), p.sign.nY);                         // 20261005 ZJH Y 方向
    o.insert(QStringLiteral("dirD"), p.sign.nD);                         // 20261005 ZJH D 方向
    o.insert(QStringLiteral("dDrive"), static_cast<int>(p.eDDrive));     // 20261005 ZJH D 驱动
    o.insert(QStringLiteral("dLine"), static_cast<int>(p.eDLine));       // 20261005 ZJH 直线驱动形式
    o.insert(QStringLiteral("rLength"), p.dRotationLength);              // 20261005 ZJH 臂长
    if (bWithCam) {                                                      // 20261005 ZJH 只有平台本体写相机安装方式
        o.insert(QStringLiteral("camPlatformType"), static_cast<int>(p.eCam));   // 20261005 ZJH 相机安装
    }
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一类 Mark 引用
bool readMarkRef(AlignJsonIn& parent, const char* szKey, AlignMarkRef* pOut, QString* pErr) {
    QJsonObject o;                                              // 20261005 ZJH 子对象
    if (!parent.optObject(szKey, &o, pErr)) return false;       // 20261005 ZJH 不是对象
    AlignJsonIn in(o, parent.pathOf(QString::fromLatin1(szKey)));   // 20261005 ZJH 子读取器
    AlignMarkRef ref;                                           // 20261005 ZJH 缺省：不做这一类
    if (!in.optString("node", &ref.strNode, pErr)) return false;                                      // 20261005 ZJH 节点名
    if (!in.optInt("candidates", &ref.nCandidateCount, 0, kAlignMaxCandidates, pErr)) return false;   // 20261005 ZJH 候补数 0..4
    ref.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = ref;              // 20261005 ZJH 输出
    return true;              // 20261005 ZJH 成功
}

// 20261005 ZJH 写一类 Mark 引用
QJsonObject markRefJson(const AlignMarkRef& ref) {
    QJsonObject o = ref.extra;                                        // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("node"), ref.strNode);                    // 20261005 ZJH 节点名
    o.insert(QStringLiteral("candidates"), ref.nCandidateCount);      // 20261005 ZJH 候补数
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一个位置
bool readPosition(const QJsonObject& o, const QString& strPath, const AlignWorkstationConfig& ws, AlignPositionConfig* pOut,
                  QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignPositionConfig pos;      // 20261005 ZJH 结果
    if (!in.has("index")) {       // 20261005 ZJH 位置号必填：缺了就不知道这一条映射给谁
        // 20261031 ZJH 报出缺位置号的那一条
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1 缺 index（位置号）").arg(strPath));
    }
    if (!in.optInt("index", &pos.nIndex, 0, ws.nPositionNum - 1, pErr)) return false;     // 20261005 ZJH 位置号 ∈ [0, N)
    if (!in.optString("station", &pos.strStation, pErr)) return false;                    // 20261005 ZJH Quartz 工位名
    if (!in.optInt("camIndex", &pos.nCamIndex, 0, ws.nCameraNum - 1, pErr)) return false;  // 20261005 ZJH 相机号 ∈ [0, CamNum)
    if (!in.optBool("enabled", &pos.bEnabled, pErr)) return false;                        // 20261005 ZJH 位置使能
    if (!readMarkRef(in, "target", &pos.target, pErr)) return false;                      // 20261005 ZJH 目标 Mark
    if (!readMarkRef(in, "object", &pos.object, pErr)) return false;                      // 20261005 ZJH 对象 Mark
    if (!readMarkRef(in, "calib", &pos.calib, pErr)) return false;                        // 20261005 ZJH 标定 Mark
    if (!readMarkRef(in, "virtualObject", &pos.virtualObject, pErr)) return false;        // 20261006 ZJH P2-3 虚拟对象 Mark（缺键 = 不做）
    // 20261005 ZJH 配了节点却没说在哪个工位：装配期就拒（否则运行时这一位置静默不拍）
    const bool bAnyNode = !pos.target.strNode.isEmpty() || !pos.object.strNode.isEmpty() || !pos.calib.strNode.isEmpty()
                          || !pos.virtualObject.strNode.isEmpty();   // 20261006 ZJH P2-3 虚拟对象节点同样要有工位
    // 20261031 ZJH 有任一 Mark 节点却没写所在工位
    if (bAnyNode && pos.strStation.isEmpty()) {
        // 20261031 ZJH 报出这一条的路径
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1 配了定位节点但缺 station（Quartz 工位名）").arg(strPath));
    }
    pos.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = pos;              // 20261005 ZJH 输出
    return true;              // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个位置
QJsonObject positionJson(const AlignPositionConfig& pos) {
    QJsonObject o = pos.extra;                                       // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("index"), pos.nIndex);                   // 20261005 ZJH 位置号
    o.insert(QStringLiteral("station"), pos.strStation);             // 20261005 ZJH 工位名
    o.insert(QStringLiteral("camIndex"), pos.nCamIndex);             // 20261005 ZJH 相机号
    o.insert(QStringLiteral("enabled"), pos.bEnabled);               // 20261005 ZJH 使能
    o.insert(QStringLiteral("target"), markRefJson(pos.target));     // 20261005 ZJH 目标 Mark
    o.insert(QStringLiteral("object"), markRefJson(pos.object));     // 20261005 ZJH 对象 Mark
    o.insert(QStringLiteral("calib"), markRefJson(pos.calib));       // 20261005 ZJH 标定 Mark
    // 20261006 ZJH P2-3 虚拟对象 Mark：配了才写（没配的位置不多出一个空键，P2-3 之前的方案存一次逐字不变）
    if (!pos.virtualObject.strNode.isEmpty() || pos.virtualObject.nCandidateCount != 0 || !pos.virtualObject.extra.isEmpty()) {
        o.insert(QStringLiteral("virtualObject"), markRefJson(pos.virtualObject));  // 20261031 ZJH 写虚拟对象 Mark
    }
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读 PLC 通道与协议形态
bool readComm(const QJsonObject& o, const QString& strPath, AlignCommConfig* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignCommConfig c;            // 20261005 ZJH 从缺省起
    BvAbsoluteAreas& a = c.areas;   // 20261005 ZJH 绝对区简写
    if (!in.optString("channel", &c.strChannel, pErr)) return false;                              // 20261005 ZJH 通道名
    if (!in.optInt("protocol", &c.nProtocol, 0, 9999, pErr)) return false;                        // 20261005 ZJH BV 协议号
    int nRegType = (c.eRegMode == BvRegMode::DoubleWord) ? 1 : 0;                                 // 20261005 ZJH RegiterType 的整数形
    if (!in.optInt("regType", &nRegType, 0, 1, pErr)) return false;                               // 20261005 ZJH 0 单字 / 1 双字
    c.eRegMode = (nRegType == 1) ? BvRegMode::DoubleWord : BvRegMode::SingleWord;                 // 20261005 ZJH 换成枚举
    if (!in.optBool("combined", &c.bCombined, pErr)) return false;                                // 20261005 ZJH 合帧
    if (!in.optBool("orderYxd", &c.bOrderYxd, pErr)) return false;                                // 20261005 ZJH YXD
    if (!in.optInt("regAddress", &c.nRegAddress, 0, kMaxRegAddress, pErr)) return false;          // 20261005 ZJH 基址 B
    if (!in.optInt("tempRegAddress", &a.nTempAddr, 0, kMaxRegAddress, pErr)) return false;        // 20261005 ZJH 临时区 T
    if (!in.optInt("qrDataAddr", &a.nQrDataAddr, 0, kMaxRegAddress, pErr)) return false;          // 20261005 ZJH 二维码区
    if (!in.optInt("qrDataAddrNum", &c.nQrDataAddrNum, 0, kMaxRegsPerRequest, pErr)) return false;   // 20261005 ZJH 二维码区字数
    if (!in.optBool("highLowerChange", &c.bHighLowerChange, pErr)) return false;                  // 20261005 ZJH 高低字节交换
    if (!in.optBool("rwObjEnable", &c.bEnableRwObj, pErr)) return false;                          // 20261005 ZJH 跨工位对象区使能
    if (!in.optInt("rwObjMode", &c.nRwObjMode, 0, 1, pErr)) return false;                         // 20261005 ZJH 0 写 / 1 读
    if (!in.optInt("rwObjAddr", &a.nRwObjAddr, 0, kMaxRegAddress, pErr)) return false;            // 20261005 ZJH 跨工位对象区地址
    if (!in.optInt("onlineOffsetAddr", &a.nOnlineOffsetAddr, 0, kMaxRegAddress, pErr)) return false;   // 20261005 ZJH 在线补偿区
    if (!in.optBool("readCamAxisEnable", &c.bEnableReadCamAxis, pErr)) return false;              // 20261005 ZJH 读相机轴使能
    if (!in.optInt("camAxisAddr", &a.nCamAxisAddr, 0, kMaxRegAddress, pErr)) return false;        // 20261005 ZJH 相机轴区
    if (!in.optInt("cimPlatformXydAddr", &a.nCimPlatformXydAddr, 0, kMaxRegAddress, pErr)) return false;        // 20261005 ZJH CIM 运动量
    if (!in.optInt("cimOffsetAddr", &a.nCimOffsetAddr, 0, kMaxRegAddress, pErr)) return false;                  // 20261005 ZJH CIM 补偿
    if (!in.optInt("cimXydPrecisionAddr", &a.nCimXydPrecisionAddr, 0, kMaxRegAddress, pErr)) return false;      // 20261005 ZJH CIM 精度
    if (!in.optInt("cimProductTolAddr", &a.nCimProductTolAddr, 0, kMaxRegAddress, pErr)) return false;          // 20261005 ZJH CIM 标准差
    if (!in.optInt("cimCamExposureAddr", &a.nCimCamExposureAddr, 0, kMaxRegAddress, pErr)) return false;        // 20261005 ZJH CIM 曝光
    if (!in.optInt("cimModelAngleLimitAddr", &a.nCimModelAngleLimitAddr, 0, kMaxRegAddress, pErr)) return false;   // 20261005 ZJH CIM 夹角
    if (!in.optInt("cimProductIndexAddr", &a.nCimProductIndexAddr, 0, kMaxRegAddress, pErr)) return false;      // 20261005 ZJH CIM 产品序号
    if (!in.optInt("cimSoftwareVersionAddr", &a.nCimSoftwareVersionAddr, 0, kMaxRegAddress, pErr)) return false;   // 20261005 ZJH CIM 版本
    if (!in.optBool("usePlatformComm", &c.bUsePlatformComm, pErr)) return false;                  // 20261005 ZJH 用工位倍率
    if (!in.optInt("unitExpX", &c.unitExp.nX, -kAlignMaxUnitExp, kAlignMaxUnitExp, pErr)) return false;   // 20261005 ZJH 工位 X 指数
    if (!in.optInt("unitExpY", &c.unitExp.nY, -kAlignMaxUnitExp, kAlignMaxUnitExp, pErr)) return false;   // 20261005 ZJH 工位 Y 指数
    if (!in.optInt("unitExpD", &c.unitExp.nD, -kAlignMaxUnitExp, kAlignMaxUnitExp, pErr)) return false;   // 20261005 ZJH 工位 D 指数
    if (!in.optBool("useSpecialComm", &c.bUseSpecialComm, pErr)) return false;                    // 20261005 ZJH FCHK 特殊握手
    if (!in.optBool("visionOnlineStatus", &c.bVisionOnlineStatus, pErr)) return false;            // 20261005 ZJH 视觉在线状态
    if (!in.optInt("rePlcSymbol", &c.nRePlcSymbol, 2, 3, pErr)) return false;                     // 20261005 ZJH {2,3}
    if (!in.optInt("rePlcSymbolFtoc", &c.nRePlcSymbolFtoc, 0, 1, pErr)) return false;             // 20261005 ZJH {0,1}
    if (!in.optInt("maxReadRegs", &c.nMaxReadRegs, 1, kMaxRegsPerRequest, pErr)) return false;    // 20261005 ZJH 单次读上限
    if (!in.optInt("maxWriteRegs", &c.nMaxWriteRegs, 1, kMaxRegsPerRequest, pErr)) return false;  // 20261005 ZJH 单次写上限
    if (!in.optBool("fixFobjAfterSearchBlock", &c.bFixFobjAfterSearchBlock, pErr)) return false;  // 20261005 ZJH X-28 修正开关
    if (!in.optBool("compatSingleFgtcDwordCode", &c.bCompatSingleFgtcDwordCode, pErr)) return false;   // 20261005 ZJH X-39 兼容开关
    if (!in.optBool("openLinkOnAnyRead", &c.bOpenLinkOnAnyRead, pErr)) return false;              // 20261005 ZJH E1 开链路修正开关
    if (!in.optBool("replyFailInsteadOfSilence", &c.bReplyFailInsteadOfSilence, pErr)) return false;   // 20261005 ZJH X-55 修正开关
    if (!in.optInt("exProtocolType", &c.nExProtocolType, 0, 100, pErr)) return false;             // 20261006 ZJH P2-2a 扩展通信协议类型（1 = Reserved1）
    c.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = c;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写 PLC 通道与协议形态
QJsonObject commJson(const AlignCommConfig& c) {
    const BvAbsoluteAreas& a = c.areas;                                                   // 20261005 ZJH 绝对区简写
    QJsonObject o = c.extra;                                                              // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("channel"), c.strChannel);                                    // 20261005 ZJH 通道名
    o.insert(QStringLiteral("protocol"), c.nProtocol);                                    // 20261005 ZJH 协议号
    o.insert(QStringLiteral("regType"), c.eRegMode == BvRegMode::DoubleWord ? 1 : 0);     // 20261005 ZJH 单 / 双字
    o.insert(QStringLiteral("combined"), c.bCombined);                                    // 20261005 ZJH 合帧
    o.insert(QStringLiteral("orderYxd"), c.bOrderYxd);                                    // 20261005 ZJH YXD
    o.insert(QStringLiteral("regAddress"), c.nRegAddress);                                // 20261005 ZJH 基址 B
    o.insert(QStringLiteral("tempRegAddress"), a.nTempAddr);                              // 20261005 ZJH 临时区 T
    o.insert(QStringLiteral("qrDataAddr"), a.nQrDataAddr);                                // 20261005 ZJH 二维码区
    o.insert(QStringLiteral("qrDataAddrNum"), c.nQrDataAddrNum);                          // 20261005 ZJH 二维码区字数
    o.insert(QStringLiteral("highLowerChange"), c.bHighLowerChange);                      // 20261005 ZJH 高低字节交换
    o.insert(QStringLiteral("rwObjEnable"), c.bEnableRwObj);                              // 20261005 ZJH 跨工位对象区使能
    o.insert(QStringLiteral("rwObjMode"), c.nRwObjMode);                                  // 20261005 ZJH 读写方向
    o.insert(QStringLiteral("rwObjAddr"), a.nRwObjAddr);                                  // 20261005 ZJH 跨工位对象区地址
    o.insert(QStringLiteral("onlineOffsetAddr"), a.nOnlineOffsetAddr);                    // 20261005 ZJH 在线补偿区
    o.insert(QStringLiteral("readCamAxisEnable"), c.bEnableReadCamAxis);                  // 20261005 ZJH 读相机轴使能
    o.insert(QStringLiteral("camAxisAddr"), a.nCamAxisAddr);                              // 20261005 ZJH 相机轴区
    o.insert(QStringLiteral("cimPlatformXydAddr"), a.nCimPlatformXydAddr);                // 20261005 ZJH CIM 运动量
    o.insert(QStringLiteral("cimOffsetAddr"), a.nCimOffsetAddr);                          // 20261005 ZJH CIM 补偿
    o.insert(QStringLiteral("cimXydPrecisionAddr"), a.nCimXydPrecisionAddr);              // 20261005 ZJH CIM 精度
    o.insert(QStringLiteral("cimProductTolAddr"), a.nCimProductTolAddr);                  // 20261005 ZJH CIM 标准差
    o.insert(QStringLiteral("cimCamExposureAddr"), a.nCimCamExposureAddr);                // 20261005 ZJH CIM 曝光
    o.insert(QStringLiteral("cimModelAngleLimitAddr"), a.nCimModelAngleLimitAddr);        // 20261005 ZJH CIM 夹角
    o.insert(QStringLiteral("cimProductIndexAddr"), a.nCimProductIndexAddr);              // 20261005 ZJH CIM 产品序号
    o.insert(QStringLiteral("cimSoftwareVersionAddr"), a.nCimSoftwareVersionAddr);        // 20261005 ZJH CIM 版本
    o.insert(QStringLiteral("usePlatformComm"), c.bUsePlatformComm);                      // 20261005 ZJH 用工位倍率
    o.insert(QStringLiteral("unitExpX"), c.unitExp.nX);                                   // 20261005 ZJH 工位 X 指数
    o.insert(QStringLiteral("unitExpY"), c.unitExp.nY);                                   // 20261005 ZJH 工位 Y 指数
    o.insert(QStringLiteral("unitExpD"), c.unitExp.nD);                                   // 20261005 ZJH 工位 D 指数
    o.insert(QStringLiteral("useSpecialComm"), c.bUseSpecialComm);                        // 20261005 ZJH FCHK 特殊握手
    o.insert(QStringLiteral("visionOnlineStatus"), c.bVisionOnlineStatus);                // 20261005 ZJH 视觉在线状态
    o.insert(QStringLiteral("rePlcSymbol"), c.nRePlcSymbol);                              // 20261005 ZJH 对位精度未达回码
    o.insert(QStringLiteral("rePlcSymbolFtoc"), c.nRePlcSymbolFtoc);                      // 20261005 ZJH FTOC 成功回码
    o.insert(QStringLiteral("maxReadRegs"), c.nMaxReadRegs);                              // 20261005 ZJH 单次读上限
    o.insert(QStringLiteral("maxWriteRegs"), c.nMaxWriteRegs);                            // 20261005 ZJH 单次写上限
    o.insert(QStringLiteral("fixFobjAfterSearchBlock"), c.bFixFobjAfterSearchBlock);      // 20261005 ZJH X-28 修正开关
    o.insert(QStringLiteral("compatSingleFgtcDwordCode"), c.bCompatSingleFgtcDwordCode);  // 20261005 ZJH X-39 兼容开关
    o.insert(QStringLiteral("openLinkOnAnyRead"), c.bOpenLinkOnAnyRead);                  // 20261005 ZJH E1 开链路修正开关
    o.insert(QStringLiteral("replyFailInsteadOfSilence"), c.bReplyFailInsteadOfSilence);  // 20261005 ZJH X-55 修正开关
    o.insert(QStringLiteral("exProtocolType"), c.nExProtocolType);                        // 20261006 ZJH P2-2a 扩展通信协议类型
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读一个轴的防撞上下限：上限必须严格大于下限（界面校验同口径，DlgPlatformOption_Align_Set）
bool readMoveLimitAxis(AlignJsonIn& in, const char* szMax, const char* szMin, double* pdMax, double* pdMin, QString* pErr) {
    double dMax = *pdMax;                                  // 20261005 ZJH 缺键保留缺省
    double dMin = *pdMin;                                  // 20261005 ZJH 缺键保留缺省
    if (!in.optDouble(szMax, &dMax, pErr)) return false;   // 20261005 ZJH 上限
    if (!in.optDouble(szMin, &dMin, pErr)) return false;   // 20261005 ZJH 下限
    if (!(dMax > dMin)) {                                  // 20261005 ZJH 上限不大于下限：任何移动都会判超限
        // 20261031 ZJH 报出两个键的路径与各自的值
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1（%2）必须大于 %3（%4）")
                              .arg(in.pathOf(QString::fromLatin1(szMax))).arg(dMax)
                              .arg(in.pathOf(QString::fromLatin1(szMin))).arg(dMin));
    }
    *pdMax = dMax;   // 20261005 ZJH 输出上限
    *pdMin = dMin;   // 20261005 ZJH 输出下限
    return true;     // 20261005 ZJH 成功
}

// 20261005 ZJH 读平台选项
bool readOptions(const QJsonObject& o, const QString& strPath, AlignPlatformOptions* pOut, QString* pErr) {
    AlignJsonIn in(o, strPath);   // 20261005 ZJH 读取器
    AlignPlatformOptions p;       // 20261005 ZJH 从结构缺省起（S-CFG-12）
    // 20261005 ZJH 补偿上限：BV 界面只把 X 限为正数，Y / D 允许负数（DlgPlatformOption_Offset 的校验不对称）；它也是 FOFS 运行时的
    // 判定上限（|值| > 上限即回失败），负数的 Y / D 让 FOFS 恒失败——那是用 BV 正规界面存得出来、PLC 看得到的行为，照收不拒
    if (!in.optDoubleRange("offsetMaxX", &p.offsetMax.dX, 0.0, 1.0e6, pErr)) return false;     // 20261005 ZJH 补偿上限 X（非负）
    if (!in.optDoubleRange("offsetMaxY", &p.offsetMax.dY, -1.0e6, 1.0e6, pErr)) return false;  // 20261005 ZJH 补偿上限 Y（可负）
    if (!in.optDoubleRange("offsetMaxD", &p.offsetMax.dD, -1.0e6, 1.0e6, pErr)) return false;  // 20261005 ZJH 补偿上限 D（可负）
    if (!readMoveLimitAxis(in, "axisMoveMaxX", "axisMoveMinX", &p.moveLimit.dMaxX, &p.moveLimit.dMinX, pErr)) return false;   // 20261005 ZJH X 限位
    if (!readMoveLimitAxis(in, "axisMoveMaxY", "axisMoveMinY", &p.moveLimit.dMaxY, &p.moveLimit.dMinY, pErr)) return false;   // 20261005 ZJH Y 限位
    if (!readMoveLimitAxis(in, "axisMoveMaxD", "axisMoveMinD", &p.moveLimit.dMaxD, &p.moveLimit.dMinD, pErr)) return false;   // 20261005 ZJH D 限位
    if (!in.optEnum("moveLimitJudgeMode", &p.moveLimit.eMode, 0, 1, pErr)) return false;     // 20261005 ZJH 0 上下限 / 1 UVWR
    if (!in.optBool("alignOneTime", &p.bAlignOneTime, pErr)) return false;                   // 20261005 ZJH 一次对位
    if (!in.optBool("alignAfterSearch", &p.bAlignAfterSearch, pErr)) return false;           // 20261005 ZJH 拍完即对位
    if (!in.optBool("oneAlignPrecision", &p.bOneAlignPrecision, pErr)) return false;         // 20261005 ZJH 一次对位精度
    if (!in.optBool("autoCopyCalibData", &p.bAutoCopyCalibData, pErr)) return false;         // 20261005 ZJH 标定自动复制
    if (!in.optBool("calibSendRelativePos", &p.calibMove.bSendRelative, pErr)) return false;  // 20261005 ZJH 标定发相对量
    if (!in.optBool("calibChangeX", &p.calibMove.bChangeX, pErr)) return false;              // 20261005 ZJH 标定 X 取反
    if (!in.optBool("calibChangeY", &p.calibMove.bChangeY, pErr)) return false;              // 20261005 ZJH 标定 Y 取反
    if (!in.optBool("calibChangeD", &p.calibMove.bChangeD, pErr)) return false;              // 20261005 ZJH 标定 D 取反
    if (!in.optEnum("targetAutoCalibAlignMode", &p.eTargetAutoCalib, 0, 2, pErr)) return false;   // 20261005 ZJH 目标自标定模式
    if (!in.optBool("askStagePosEachMove", &p.bAskStagePosEachMove, pErr)) return false;     // 20261005 ZJH 移动前读轴位
    if (!in.optBool("targetPosSame", &p.bTargetPosSame, pErr)) return false;                 // 20261005 ZJH 目标位置一致
    if (!in.optBool("objectPosSame", &p.bObjectPosSame, pErr)) return false;                 // 20261005 ZJH 对象位置一致
    if (!in.optBool("searchShutter", &p.bSearchShutter, pErr)) return false;                 // 20261005 ZJH 按模板切曝光
    if (!in.optBool("searchRetry", &p.bSearchRetry, pErr)) return false;                     // 20261005 ZJH 失败重拍
    if (!in.optInt("searchTimes", &p.nSearchTimes, 1, kAlignMaxSearchTimes, pErr)) return false;   // 20261005 ZJH 重拍次数 [1,10]
    if (!in.optBool("saveAlignPos", &p.bSaveAlignPos, pErr)) return false;                   // 20261005 ZJH 落盘 SearchData
    if (!in.optBool("searchCandidate", &p.bSearchCandidate, pErr)) return false;             // 20261005 ZJH 候补定位
    if (!in.optBool("exeObjectCheckWhenAlign", &p.bExeObjectCheckWhenAlign, pErr)) return false;   // 20261005 ZJH 对象检查只在对位时
    if (!in.optBool("exeTargetCheckWhenAlign", &p.bExeTargetCheckWhenAlign, pErr)) return false;   // 20261005 ZJH 目标检查只在对位时
    if (!in.optBool("benchTarget", &p.bBenchTarget, pErr)) return false;                     // 20261005 ZJH 保留目标基准
    if (!in.optBool("benchObject", &p.bBenchObject, pErr)) return false;                     // 20261005 ZJH 保留对象基准
    // 20261005 ZJH P2+ 才用、但 07-R-20 列了结构缺省的几项：有类型字段，缺键取 BV 结构缺省（不放 extra 里靠导入时有没有）
    if (!in.optDouble("rePickOffsetMaxX", &p.vRePickOffsetMax.dX, pErr)) return false;       // 20261005 ZJH 重复拾取判定 X（px，缺省 10）
    if (!in.optDouble("rePickOffsetMaxY", &p.vRePickOffsetMax.dY, pErr)) return false;       // 20261005 ZJH 重复拾取判定 Y（px，缺省 10）
    if (!in.optDouble("calibCheckRangeX", &p.calibCheckRange.dX, pErr)) return false;        // 20261005 ZJH 移动轴验证标定范围 X（mm，缺省 2）
    if (!in.optDouble("calibCheckRangeY", &p.calibCheckRange.dY, pErr)) return false;        // 20261005 ZJH 范围 Y（mm，缺省 2）
    if (!in.optDouble("calibCheckRangeD", &p.calibCheckRange.dD, pErr)) return false;        // 20261005 ZJH 范围 D（度，缺省 2）
    if (!in.optBool("objectSearchExProduct", &p.bObjectSearchExProduct, pErr)) return false;  // 20261005 ZJH 对象拍照序号当扩展号（缺省真）
    if (!in.optBool("targetSearchExProduct", &p.bTargetSearchExProduct, pErr)) return false;  // 20261005 ZJH 目标拍照序号当扩展号（缺省真）
    if (!in.optBool("alignExProduct", &p.bAlignExProduct, pErr)) return false;               // 20261005 ZJH 对位指令序号当扩展号（缺省真）
    if (!in.optBool("multiTarget", &p.bEnableMultiTarget, pErr)) return false;               // 20261006 ZJH P2-2a 多目标对位
    if (!in.optBool("alignBenchCenter", &p.bEnableAlignBenchCenter, pErr)) return false;     // 20261006 ZJH P2-2a 居中基准对位
    if (!in.optInt("tarInfoCommModeInDiffPc", &p.nTarInfoCommModeInDiffPc, 0, 2, pErr)) return false;   // 20261006 ZJH P2-2b 跨 PC 目标 0 / 1 / 2
    if (!in.optBool("manualAfTarSearchFail", &p.bManualAfTarSearchFail, pErr)) return false;            // 20261006 ZJH P2-2b 目标失败手动选点
    if (!in.optBool("manualAfObjSearchFail", &p.bManualAfObjSearchFail, pErr)) return false;            // 20261006 ZJH P2-2b 对象失败手动选点
    if (!in.optBool("setVisionManualSearchToPlc", &p.bSetVisionManualSearchToPlc, pErr)) return false;  // 20261006 ZJH P2-2b 手动选点通知 PLC
    // 20261006 ZJH P2-2b 手动选点上限：1 s .. 10 min（0 或负数会让选点一弹出就超时，过大等于没有上限，都是配错）
    if (!in.optInt("manualPickTimeoutMs", &p.nManualPickTimeoutMs, 1000, 600000, pErr)) return false;
    if (!in.optBool("sizeCheckAngleEnable", &p.bSizeCheckAngleEnable, pErr)) return false;             // 20261006 ZJH P2-2b 尺寸复核角度检查（X-47 修正开关）
    if (!in.optBool("positionVirtualMode", &p.bPositionVirtualMode, pErr)) return false;               // 20261006 ZJH P2-3 目标与对象位置虚拟模式总开关
    if (!in.optBool("applyVirtualParamsNow", &p.bApplyVirtualParamsNow, pErr)) return false;           // 20261007 ZJH P2-5b D-149 修正开关
    p.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = p;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写平台选项
QJsonObject optionsJson(const AlignPlatformOptions& p) {
    QJsonObject o = p.extra;                                                              // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("offsetMaxX"), p.offsetMax.dX);                               // 20261005 ZJH 补偿上限 X
    o.insert(QStringLiteral("offsetMaxY"), p.offsetMax.dY);                               // 20261005 ZJH 补偿上限 Y
    o.insert(QStringLiteral("offsetMaxD"), p.offsetMax.dD);                               // 20261005 ZJH 补偿上限 D
    o.insert(QStringLiteral("axisMoveMaxX"), p.moveLimit.dMaxX);                          // 20261005 ZJH X 上限
    o.insert(QStringLiteral("axisMoveMaxY"), p.moveLimit.dMaxY);                          // 20261005 ZJH Y 上限
    o.insert(QStringLiteral("axisMoveMaxD"), p.moveLimit.dMaxD);                          // 20261005 ZJH D 上限
    o.insert(QStringLiteral("axisMoveMinX"), p.moveLimit.dMinX);                          // 20261005 ZJH X 下限
    o.insert(QStringLiteral("axisMoveMinY"), p.moveLimit.dMinY);                          // 20261005 ZJH Y 下限
    o.insert(QStringLiteral("axisMoveMinD"), p.moveLimit.dMinD);                          // 20261005 ZJH D 下限
    o.insert(QStringLiteral("moveLimitJudgeMode"), static_cast<int>(p.moveLimit.eMode));  // 20261005 ZJH 判定方式
    o.insert(QStringLiteral("alignOneTime"), p.bAlignOneTime);                            // 20261005 ZJH 一次对位
    o.insert(QStringLiteral("alignAfterSearch"), p.bAlignAfterSearch);                    // 20261005 ZJH 拍完即对位
    o.insert(QStringLiteral("oneAlignPrecision"), p.bOneAlignPrecision);                  // 20261005 ZJH 一次对位精度
    o.insert(QStringLiteral("autoCopyCalibData"), p.bAutoCopyCalibData);                  // 20261005 ZJH 标定自动复制
    o.insert(QStringLiteral("calibSendRelativePos"), p.calibMove.bSendRelative);          // 20261005 ZJH 标定发相对量
    o.insert(QStringLiteral("calibChangeX"), p.calibMove.bChangeX);                       // 20261005 ZJH 标定 X 取反
    o.insert(QStringLiteral("calibChangeY"), p.calibMove.bChangeY);                       // 20261005 ZJH 标定 Y 取反
    o.insert(QStringLiteral("calibChangeD"), p.calibMove.bChangeD);                       // 20261005 ZJH 标定 D 取反
    o.insert(QStringLiteral("targetAutoCalibAlignMode"), static_cast<int>(p.eTargetAutoCalib));   // 20261005 ZJH 目标自标定模式
    o.insert(QStringLiteral("askStagePosEachMove"), p.bAskStagePosEachMove);              // 20261005 ZJH 移动前读轴位
    o.insert(QStringLiteral("targetPosSame"), p.bTargetPosSame);                          // 20261005 ZJH 目标位置一致
    o.insert(QStringLiteral("objectPosSame"), p.bObjectPosSame);                          // 20261005 ZJH 对象位置一致
    o.insert(QStringLiteral("searchShutter"), p.bSearchShutter);                          // 20261005 ZJH 按模板切曝光
    o.insert(QStringLiteral("searchRetry"), p.bSearchRetry);                              // 20261005 ZJH 失败重拍
    o.insert(QStringLiteral("searchTimes"), p.nSearchTimes);                              // 20261005 ZJH 重拍次数
    o.insert(QStringLiteral("saveAlignPos"), p.bSaveAlignPos);                            // 20261005 ZJH 落盘 SearchData
    o.insert(QStringLiteral("searchCandidate"), p.bSearchCandidate);                      // 20261005 ZJH 候补定位
    o.insert(QStringLiteral("exeObjectCheckWhenAlign"), p.bExeObjectCheckWhenAlign);      // 20261005 ZJH 对象检查只在对位时
    o.insert(QStringLiteral("exeTargetCheckWhenAlign"), p.bExeTargetCheckWhenAlign);      // 20261005 ZJH 目标检查只在对位时
    o.insert(QStringLiteral("benchTarget"), p.bBenchTarget);                              // 20261005 ZJH 保留目标基准
    o.insert(QStringLiteral("benchObject"), p.bBenchObject);                              // 20261005 ZJH 保留对象基准
    o.insert(QStringLiteral("rePickOffsetMaxX"), p.vRePickOffsetMax.dX);                  // 20261005 ZJH 重复拾取判定 X
    o.insert(QStringLiteral("rePickOffsetMaxY"), p.vRePickOffsetMax.dY);                  // 20261005 ZJH 重复拾取判定 Y
    o.insert(QStringLiteral("calibCheckRangeX"), p.calibCheckRange.dX);                   // 20261005 ZJH 移动轴验证标定范围 X
    o.insert(QStringLiteral("calibCheckRangeY"), p.calibCheckRange.dY);                   // 20261005 ZJH 范围 Y
    o.insert(QStringLiteral("calibCheckRangeD"), p.calibCheckRange.dD);                   // 20261005 ZJH 范围 D
    o.insert(QStringLiteral("objectSearchExProduct"), p.bObjectSearchExProduct);          // 20261005 ZJH 对象拍照序号当扩展号
    o.insert(QStringLiteral("targetSearchExProduct"), p.bTargetSearchExProduct);          // 20261005 ZJH 目标拍照序号当扩展号
    o.insert(QStringLiteral("alignExProduct"), p.bAlignExProduct);                        // 20261005 ZJH 对位指令序号当扩展号
    o.insert(QStringLiteral("multiTarget"), p.bEnableMultiTarget);                        // 20261006 ZJH P2-2a 多目标对位
    o.insert(QStringLiteral("alignBenchCenter"), p.bEnableAlignBenchCenter);              // 20261006 ZJH P2-2a 居中基准对位
    o.insert(QStringLiteral("tarInfoCommModeInDiffPc"), p.nTarInfoCommModeInDiffPc);      // 20261006 ZJH P2-2b 跨 PC 目标
    o.insert(QStringLiteral("manualAfTarSearchFail"), p.bManualAfTarSearchFail);          // 20261006 ZJH P2-2b 目标失败手动选点
    o.insert(QStringLiteral("manualAfObjSearchFail"), p.bManualAfObjSearchFail);          // 20261006 ZJH P2-2b 对象失败手动选点
    o.insert(QStringLiteral("setVisionManualSearchToPlc"), p.bSetVisionManualSearchToPlc);   // 20261006 ZJH P2-2b 手动选点通知 PLC
    o.insert(QStringLiteral("manualPickTimeoutMs"), p.nManualPickTimeoutMs);              // 20261006 ZJH P2-2b 手动选点上限
    o.insert(QStringLiteral("sizeCheckAngleEnable"), p.bSizeCheckAngleEnable);            // 20261006 ZJH P2-2b 尺寸复核角度检查
    o.insert(QStringLiteral("positionVirtualMode"), p.bPositionVirtualMode);              // 20261006 ZJH P2-3 位置虚拟总开关
    o.insert(QStringLiteral("applyVirtualParamsNow"), p.bApplyVirtualParamsNow);          // 20261007 ZJH P2-5b D-149 修正开关
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 组合约束（S-CFG-09，配置工具「设置」按钮的校验 CTD:612-670）：
// 位置 ≥ 相机；分离时相机 ≥ 2 且位置 ∈ {4,6,…,16}；不分离时位置 ≤ 8。扩展数范围已在读的时候核过
bool checkTopology(const AlignWorkstationConfig& ws, const QString& strPath, QString* pErr) {
    if (ws.nPositionNum < ws.nCameraNum) {   // 20261005 ZJH 相机比位置还多
        // 20261031 ZJH 报出工位路径、位置数与相机数
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1：位置数 %2 不能少于相机数 %3")
                              .arg(strPath).arg(ws.nPositionNum).arg(ws.nCameraNum));
    }
    if (ws.bTargetObjectSeparate) {   // 20261005 ZJH 目标 / 对象分离
        if (ws.nCameraNum < 2) {      // 20261005 ZJH 分离至少两台相机
            // 20261031 ZJH 报出工位路径与相机数
            return fail(pErr, QCoreApplication::translate("AlignConfig", "%1：目标 / 对象分离时相机数至少 2，当前 %2")
                                  .arg(strPath).arg(ws.nCameraNum));
        }
        if (ws.nPositionNum < 4 || (ws.nPositionNum % 2) != 0) {   // 20261005 ZJH 分离时位置数只能是 4、6、…、16
            // 20261031 ZJH 报出工位路径与位置数
            return fail(pErr, QCoreApplication::translate("AlignConfig", "%1：目标 / 对象分离时位置数只能是 4、6、…、16，当前 %2")
                                  .arg(strPath).arg(ws.nPositionNum));
        }
    } else if (ws.nPositionNum > 8) {   // 20261005 ZJH 不分离时位置数 ≤ 8（C-06）
        // 20261031 ZJH 报出工位路径与位置数
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1：目标 / 对象不分离时位置数不能超过 8，当前 %2")
                              .arg(strPath).arg(ws.nPositionNum));
    }
    return true;   // 20261005 ZJH 组合合法
}

// 20261005 ZJH 读一个 BV 工位。nArrayIndex：在 workstations 数组里的下标（bvIndex 缺省取它）
bool readWorkstation(const QJsonObject& o, int nArrayIndex, AlignWorkstationConfig* pOut, QString* pErr) {
    const QString strBase = alignIndexPath(QStringLiteral("align.workstations"), nArrayIndex);   // 20261005 ZJH 起始路径
    AlignJsonIn in0(o, strBase);                       // 20261005 ZJH 先只读名字，好把名字带进后面的路径
    QString strName;                                   // 20261005 ZJH 工位标识
    if (!in0.optString("name", &strName, pErr)) return false;   // 20261005 ZJH 类型不对
    if (!isValidDirName(strName)) {                    // 20261005 ZJH 它也是运行数据目录名
        // 20261031 ZJH 名字不合法：报出路径与当前名字，并列出全部规则
        return fail(pErr, QCoreApplication::translate("AlignConfig", "%1.name 不能为空、不能含 \\ / : * ? \" < > | 与首尾空白、不能以「.」开头或结尾、"
                                                                     "不能以 .old / .staging 结尾、不能是 CON / NUL / COM1 这类设备名（它是运行数据目录名），当前「%2」")
                              .arg(strBase, strName));
    }
    const QString strPath = QStringLiteral("%1(%2)").arg(strBase, strName);   // 20261005 ZJH 带名字的路径：现场一眼看出是哪个工位
    AlignJsonIn in(o, strPath);                        // 20261005 ZJH 正式读取器
    AlignWorkstationConfig ws;                         // 20261005 ZJH 结果
    ws.nBvIndex = nArrayIndex;                         // 20261005 ZJH bvIndex 缺省 = 数组下标
    if (!in.optString("name", &ws.strName, pErr)) return false;                                   // 20261005 ZJH 名字（登记为已读）
    if (!in.optInt("bvIndex", &ws.nBvIndex, 0, 9999, pErr)) return false;                         // 20261005 ZJH g
    if (!in.optString("displayName", &ws.strDisplayName, pErr)) return false;                     // 20261005 ZJH 显示名
    QJsonObject oPlat;                                                                            // 20261005 ZJH 平台本体子对象
    if (!in.optObject("platform", &oPlat, pErr)) return false;                                    // 20261005 ZJH 取子对象
    if (!readPlatform(oPlat, in.pathOf(QStringLiteral("platform")), true, &ws.platform, &ws.platformExtra, pErr)) return false;   // 20261005 ZJH 平台本体
    QJsonObject oMid;                                                                             // 20261005 ZJH 中间平台子对象
    if (!in.optObject("midPlatform", &oMid, pErr)) return false;                                  // 20261005 ZJH 取子对象
    if (!readPlatform(oMid, in.pathOf(QStringLiteral("midPlatform")), false, &ws.midPlatform, &ws.midPlatformExtra, pErr)) return false;   // 20261005 ZJH 中间平台
    if (!in.optInt("posNum", &ws.nPositionNum, 1, kAlignMaxPositionNum, pErr)) return false;      // 20261005 ZJH 位置数
    if (!in.optInt("camNum", &ws.nCameraNum, 1, kAlignMaxCameraNum, pErr)) return false;          // 20261005 ZJH 相机数
    if (!in.optBool("targetObjectSeparate", &ws.bTargetObjectSeparate, pErr)) return false;       // 20261005 ZJH 分离
    if (!in.optEnum("targetMoveType", &ws.eTargetMove, 0, 1, pErr)) return false;                 // 20261005 ZJH 目标随平台
    if (!in.optBool("shareCamSystem", &ws.bShareCamSystem, pErr)) return false;                   // 20261005 ZJH 共享相机
    if (!in.optBool("productFaChd", &ws.bProductFaChd, pErr)) return false;                       // 20261005 ZJH 大小品种
    if (!in.optInt("calibExtensionNum", &ws.nCalibExtensionNum, 0, kAlignMaxCalibExtension, pErr)) return false;   // 20261005 ZJH 扩展数
    if (!checkTopology(ws, strPath, pErr)) return false;                                          // 20261005 ZJH 组合约束
    QJsonArray arrPos;                                                                            // 20261005 ZJH 位置映射数组
    if (!in.optArray("positions", &arrPos, nullptr, pErr)) return false;                          // 20261005 ZJH 取数组
    QSet<int> setIndex;                                                                           // 20261005 ZJH 位置号查重
    for (int i = 0; i < arrPos.size(); ++i) {                                                     // 20261005 ZJH 逐条读，边界 = 数组长度
        const QString strPosPath = alignIndexPath(in.pathOf(QStringLiteral("positions")), i);     // 20261005 ZJH 这一条的路径
        QJsonObject oPos;                                                                         // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrPos.at(i), strPosPath, &oPos, pErr)) return false;               // 20261005 ZJH 必须是对象
        AlignPositionConfig pos;                                                                  // 20261005 ZJH 一条映射
        if (!readPosition(oPos, strPosPath, ws, &pos, pErr)) return false;                        // 20261005 ZJH 读
        if (setIndex.contains(pos.nIndex)) {                                                      // 20261005 ZJH 同一位置号映射两次：取哪条全看遍历顺序
            // 20261031 ZJH 报出这一条的路径与重复的位置号
            return fail(pErr, QCoreApplication::translate("AlignConfig", "%1：位置号 %2 重复").arg(strPosPath).arg(pos.nIndex));
        }
        setIndex.insert(pos.nIndex);                                                              // 20261005 ZJH 登记
        ws.vecPositions.push_back(pos);                                                           // 20261005 ZJH 收下
    }
    QJsonObject oComm;                                                                            // 20261005 ZJH 通信子对象
    if (!in.optObject("comm", &oComm, pErr)) return false;                                        // 20261005 ZJH 取子对象
    if (!readComm(oComm, in.pathOf(QStringLiteral("comm")), &ws.comm, pErr)) return false;        // 20261005 ZJH 读通信
    QJsonObject oOpt;                                                                             // 20261005 ZJH 平台选项子对象
    if (!in.optObject("options", &oOpt, pErr)) return false;                                      // 20261005 ZJH 取子对象
    if (!readOptions(oOpt, in.pathOf(QStringLiteral("options")), &ws.options, pErr)) return false;   // 20261005 ZJH 读平台选项
    ws.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = ws;              // 20261005 ZJH 输出
    return true;             // 20261005 ZJH 成功
}

// 20261005 ZJH 写一个 BV 工位
QJsonObject workstationJson(const AlignWorkstationConfig& ws) {
    QJsonObject o = ws.extra;                                                              // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("name"), ws.strName);                                          // 20261005 ZJH 工位标识
    o.insert(QStringLiteral("bvIndex"), ws.nBvIndex);                                      // 20261005 ZJH g
    o.insert(QStringLiteral("displayName"), ws.strDisplayName);                            // 20261005 ZJH 显示名
    o.insert(QStringLiteral("platform"), platformJson(ws.platform, true, ws.platformExtra));          // 20261005 ZJH 平台本体
    o.insert(QStringLiteral("midPlatform"), platformJson(ws.midPlatform, false, ws.midPlatformExtra));   // 20261005 ZJH 中间平台
    o.insert(QStringLiteral("posNum"), ws.nPositionNum);                                   // 20261005 ZJH 位置数
    o.insert(QStringLiteral("camNum"), ws.nCameraNum);                                     // 20261005 ZJH 相机数
    o.insert(QStringLiteral("targetObjectSeparate"), ws.bTargetObjectSeparate);            // 20261005 ZJH 分离
    o.insert(QStringLiteral("targetMoveType"), static_cast<int>(ws.eTargetMove));          // 20261005 ZJH 目标随平台
    o.insert(QStringLiteral("shareCamSystem"), ws.bShareCamSystem);                        // 20261005 ZJH 共享相机
    o.insert(QStringLiteral("productFaChd"), ws.bProductFaChd);                            // 20261005 ZJH 大小品种
    o.insert(QStringLiteral("calibExtensionNum"), ws.nCalibExtensionNum);                  // 20261005 ZJH 扩展数
    QJsonArray arrPos;                                                                     // 20261005 ZJH 位置数组
    for (const AlignPositionConfig& pos : ws.vecPositions) {                               // 20261005 ZJH 逐条写
        arrPos.append(positionJson(pos));                                                  // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("positions"), arrPos);                                         // 20261005 ZJH 位置映射
    o.insert(QStringLiteral("comm"), commJson(ws.comm));                                   // 20261005 ZJH 通信
    o.insert(QStringLiteral("options"), optionsJson(ws.options));                          // 20261005 ZJH 平台选项
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 读系统级
bool readSystem(const QJsonObject& o, AlignSystemConfig* pOut, QString* pErr) {
    AlignJsonIn in(o, QStringLiteral("align.system"));   // 20261005 ZJH 读取器
    AlignSystemConfig s;                                 // 20261005 ZJH 从结构缺省起
    if (!in.optInt("commXYUnitExp", &s.unitExp.nXY, -kAlignMaxUnitExp, kAlignMaxUnitExp, pErr)) return false;   // 20261005 ZJH XY 指数
    if (!in.optInt("commDUnitExp", &s.unitExp.nD, -kAlignMaxUnitExp, kAlignMaxUnitExp, pErr)) return false;     // 20261005 ZJH D 指数
    if (!in.optInt("commDelayMs", &s.nCommDelayMs, 0, kMaxDelayMs, pErr)) return false;                         // 20261005 ZJH 发送延时
    if (!in.optInt("maxFaJobNums", &s.nMaxFaJobNums, 0, 9999, pErr)) return false;                              // 20261005 ZJH 大品种数（0 按 1 计）
    if (!in.optInt("maxChildJobNums", &s.nMaxChildJobNums, 0, 9999, pErr)) return false;                        // 20261005 ZJH 小品种数
    if (!in.optBool("checkModeOnly", &s.bCheckModeOnly, pErr)) return false;                                    // 20261005 ZJH 强制检查模式
    if (!in.optBool("change2um", &s.bChange2um, pErr)) return false;                                            // 20261007 ZJH P2-5b μm 显示
    s.extra = in.extra();   // 20261005 ZJH 未知键
    *pOut = s;              // 20261005 ZJH 输出
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 写系统级
QJsonObject systemJson(const AlignSystemConfig& s) {
    QJsonObject o = s.extra;                                       // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("commXYUnitExp"), s.unitExp.nXY);      // 20261005 ZJH XY 指数
    o.insert(QStringLiteral("commDUnitExp"), s.unitExp.nD);        // 20261005 ZJH D 指数
    o.insert(QStringLiteral("commDelayMs"), s.nCommDelayMs);       // 20261005 ZJH 发送延时
    o.insert(QStringLiteral("maxFaJobNums"), s.nMaxFaJobNums);     // 20261005 ZJH 大品种数
    o.insert(QStringLiteral("maxChildJobNums"), s.nMaxChildJobNums);   // 20261005 ZJH 小品种数
    o.insert(QStringLiteral("checkModeOnly"), s.bCheckModeOnly);   // 20261005 ZJH 强制检查模式
    o.insert(QStringLiteral("change2um"), s.bChange2um);           // 20261007 ZJH P2-5b μm 显示
    return o;   // 20261005 ZJH 返回
}

// 20261005 ZJH 角色名（报错用）：目标 / 对象 / 标定
QString roleName(int nRole) {
    switch (nRole) {   // 20261005 ZJH 0 目标 / 1 对象 / 3 虚拟对象 / 其余 标定
        case 0: return QCoreApplication::translate("AlignConfig", "目标");   // 20261005 ZJH 目标 Mark
        case 1: return QCoreApplication::translate("AlignConfig", "对象");   // 20261005 ZJH 对象 Mark
        case 3: return QCoreApplication::translate("AlignConfig", "虚拟对象");   // 20261006 ZJH P2-3 虚拟对象 Mark
        default: break;                                                       // 20261005 ZJH 其余落到标定
    }
    return QCoreApplication::translate("AlignConfig", "标定");   // 20261005 ZJH 标定 Mark
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH AlignWorkstationConfig
// ---------------------------------------------------------------------------

const AlignPositionConfig* AlignWorkstationConfig::position(int nIndex) const {
    for (const AlignPositionConfig& pos : vecPositions) {   // 20261005 ZJH 线性找（位置数 ≤ 16）
        if (pos.nIndex == nIndex) {                         // 20261005 ZJH 命中
            return &pos;                                    // 20261005 ZJH 返回这条映射
        }
    }
    return nullptr;   // 20261005 ZJH 没映射
}

// 20261031 ZJH 把本工位的通信设置与系统级单位指数组装成 PLC 链路协议层的选项
BvLinkOptions AlignWorkstationConfig::linkOptions(const AlignSystemConfig& sys) const {
    BvLinkOptions o;                                                   // 20261005 ZJH 从协议层缺省起（等待时长等常量不动）
    o.nBaseAddr = comm.nRegAddress;                                    // 20261005 ZJH 基址 B
    o.eMode = comm.eRegMode;                                           // 20261005 ZJH 单 / 双字
    o.bCombined = comm.bCombined;                                      // 20261005 ZJH 分体 / 合帧
    o.bYxd = comm.bOrderYxd;                                           // 20261005 ZJH YXD
    o.exp = bvEffectiveUnitExp(comm.bUsePlatformComm, sys.unitExp, comm.unitExp);   // 20261005 ZJH 生效倍率（S-REG-09，C-11 不得写死）
    o.areas = comm.areas;                                              // 20261005 ZJH 绝对区
    o.ePlatform = platform.eType;                                      // 20261005 ZJH 平台类型
    o.nRePlcSymbol = comm.nRePlcSymbol;                                // 20261005 ZJH 对位精度未达回码
    o.nRePlcSymbolFtoc = comm.nRePlcSymbolFtoc;                        // 20261005 ZJH FTOC 成功回码
    o.bVisionOnlineStatus = comm.bVisionOnlineStatus;                  // 20261005 ZJH 视觉在线状态
    o.bUseSpecialComm = comm.bUseSpecialComm;                          // 20261005 ZJH FCHK 特殊握手
    o.nMaxWriteRegAddrNum = comm.nMaxWriteRegs;                        // 20261005 ZJH 单包写上限
    o.bFixFobjAfterSearchBlock = comm.bFixFobjAfterSearchBlock;        // 20261005 ZJH X-28 修正开关
    o.bCompatSingleFgtcDwordCode = comm.bCompatSingleFgtcDwordCode;    // 20261005 ZJH X-39 兼容开关
    o.bOpenLinkOnAnyRead = comm.bOpenLinkOnAnyRead;                    // 20261005 ZJH E1 开链路修正开关
    o.bReplyFailInsteadOfSilence = comm.bReplyFailInsteadOfSilence;    // 20261005 ZJH X-55 修正开关
    return o;   // 20261005 ZJH 返回
}

// 20261031 ZJH 本工位的品种总数：大品种数乘小品种数
int AlignWorkstationConfig::productCount(const AlignSystemConfig& sys) const {
    const int nFa = std::max(1, sys.nMaxFaJobNums);                          // 20261005 ZJH 大品种数至少按 1 计（VBA:54782-54791）
    const int nChd = bProductFaChd ? std::max(1, sys.nMaxChildJobNums) : 1;  // 20261005 ZJH 单层模式小品种按 1 计
    return nFa * nChd;                                                       // 20261005 ZJH 返回品种数（S-CFG-08）
}

// 20261031 ZJH 列出本工位用到、但当前版本还不支持的功能，每条一句原因，空表表示全部支持
QStringList AlignWorkstationConfig::unsupportedReasons() const {
    QStringList lst;   // 20261005 ZJH 收集全部原因（一次说全，免得改一条再撞下一条）
    if (platform.eType != PlatformType::XYD) {   // 20261005 ZJH P1 只做 XYD
        // 20261031 ZJH 报出工位名与平台类型值
        lst << QCoreApplication::translate("AlignConfig", "对位工位 %1：平台类型 %2 不在 P1 范围（只支持 0 = XYD）")
                   .arg(strName).arg(static_cast<int>(platform.eType));
    }
    if (midPlatform.eType != PlatformType::XYD) {   // 20261005 ZJH 中间平台只实现 XYD（UVW 归 P6）
        // 20261031 ZJH 报出工位名与中间平台类型值
        lst << QCoreApplication::translate("AlignConfig", "对位工位 %1：中间平台类型 %2 不在 P1 范围（只支持 0 = XYD）")
                   .arg(strName).arg(static_cast<int>(midPlatform.eType));
    }
    if (platform.eCam != CamPlatformType::SepFix) {   // 20261005 ZJH P1 只做相机固定
        // 20261031 ZJH 报出工位名与相机安装方式值
        lst << QCoreApplication::translate("AlignConfig", "对位工位 %1：相机安装方式 %2 不在 P1 范围（只支持 0 = 独立固定）")
                   .arg(strName).arg(static_cast<int>(platform.eCam));
    }
    // 20261006 ZJH P2-2a：多标定扩展（S-SNP-13、S-PIX-04 扩展部分）已接进引擎，不再列为不支持
    const int nPairs = alignPairCount(layout());   // 20261005 ZJH 每侧点数（几 v 几）
    // 20261006 ZJH P2-2a：3v3 / 4v4 / 5v5 已接进引擎；只剩「位置数与分离的组合没有对应的 NvsN」（BV 分派 default 返回 FALSE，
    // 如不分离 6..8 位、分离 12..16 位）仍不支持——BV 在这种工位上每次对位都失败
    if (nPairs < 1) {
        // 20261031 ZJH 报出工位名、位置数与是否分离
        lst << QCoreApplication::translate("AlignConfig", "对位工位 %1：位置数 %2（%3）没有对应的对位方式（只有每侧 1..5 个点的 1v1…5v5）")
                   .arg(strName).arg(nPositionNum)
                   .arg(bTargetObjectSeparate ? QCoreApplication::translate("AlignConfig", "目标对象分离")
                                              : QCoreApplication::translate("AlignConfig", "不分离"));
    }
    // 20261005 ZJH P1 的 PLC 协议：基恩士上位链路 65（网口）/ 62（串口）、三菱 MC 3E 二进制 34（网口）/ 36（UDP）/ 64（基恩士走 MC）
    const int nProto = comm.nProtocol;   // 20261005 ZJH 协议号
    // 20261031 ZJH 协议号不在支持的五种之内
    if (nProto != 65 && nProto != 62 && nProto != 34 && nProto != 36 && nProto != 64) {
        // 20261031 ZJH 报出工位名与协议号
        lst << QCoreApplication::translate("AlignConfig", "对位工位 %1：PLC 协议号 %2 不在 P1 范围（只支持 62 / 65 / 34 / 36 / 64）")
                   .arg(strName).arg(nProto);
    }
    return lst;   // 20261005 ZJH 返回原因表（空 = 全部支持）
}

// ---------------------------------------------------------------------------
// 20261005 ZJH AlignConfig
// ---------------------------------------------------------------------------

bool AlignConfig::fromJson(const QJsonObject& o, AlignConfig* pOut, QString* pErr) {
    if (pOut == nullptr) {   // 20261005 ZJH 防御：调用方写错
        // 20261031 ZJH 输出指针为空时直接报错
        return fail(pErr, QCoreApplication::translate("AlignConfig", "AlignConfig::fromJson：输出指针为空"));
    }
    AlignConfig cfg;          // 20261005 ZJH 先在局部读，全部合法才整体改写 *pOut
    if (o.isEmpty()) {        // 20261005 ZJH 空段 = 没有对位：既有方案一个字不改就走这条路
        *pOut = cfg;          // 20261005 ZJH 输出空配置
        return true;          // 20261005 ZJH 合法
    }
    AlignJsonIn in(o, QStringLiteral("align"));   // 20261005 ZJH 顶层读取器
    if (!in.optInt("version", &cfg.nVersion, 1, 1000000, pErr)) return false;   // 20261005 ZJH 段格式版本（缺键按 1）
    if (cfg.nVersion > kAlignConfigVersion) {   // 20261005 ZJH 比本程序新：新语义会被静默丢掉照跑，必须拒绝（同 FileFormat 的规矩）
        // 20261031 ZJH 报出段版本与本程序认得的版本
        return fail(pErr, QCoreApplication::translate("AlignConfig", "align 段的格式版本 %1 比本程序认得的 %2 新，请用更新版本的程序打开")
                              .arg(cfg.nVersion).arg(kAlignConfigVersion));
    }
    QJsonObject oSys;                                                // 20261005 ZJH 系统级子对象
    if (!in.optObject("system", &oSys, pErr)) return false;          // 20261005 ZJH 取子对象
    if (!readSystem(oSys, &cfg.system, pErr)) return false;          // 20261005 ZJH 读系统级
    QJsonArray arrWs;                                                // 20261005 ZJH 工位数组
    if (!in.optArray("workstations", &arrWs, nullptr, pErr)) return false;   // 20261005 ZJH 取数组
    if (arrWs.size() > kAlignMaxWorkstations) {                      // 20261005 ZJH 每系统平台 ≤ 6（S-CFG-09）
        // 20261031 ZJH 报出上限与实际工位数
        return fail(pErr, QCoreApplication::translate("AlignConfig", "align.workstations 最多 %1 个工位，当前 %2")
                              .arg(kAlignMaxWorkstations).arg(arrWs.size()));
    }
    QSet<QString> setNames;   // 20261005 ZJH 工位名查重（不分大小写：它是 Windows 目录名）
    QSet<int> setBvIndex;     // 20261005 ZJH BV 序号查重
    for (int i = 0; i < arrWs.size(); ++i) {   // 20261005 ZJH 逐个工位读，边界 = 数组长度
        const QString strPath = alignIndexPath(QStringLiteral("align.workstations"), i);   // 20261005 ZJH 元素路径
        QJsonObject oWs;                                                                     // 20261005 ZJH 元素对象
        if (!alignObjectFrom(arrWs.at(i), strPath, &oWs, pErr)) return false;               // 20261005 ZJH 必须是对象
        AlignWorkstationConfig ws;                                                           // 20261005 ZJH 一个工位
        if (!readWorkstation(oWs, i, &ws, pErr)) return false;                               // 20261005 ZJH 读
        const QString strKey = ws.strName.toLower();                                         // 20261005 ZJH 查重键
        if (setNames.contains(strKey)) {   // 20261005 ZJH 重名：两个工位会写进同一个运行数据目录
            // 20261031 ZJH 报出重名的工位
            return fail(pErr, QCoreApplication::translate("AlignConfig", "align.workstations 里工位名重复（不分大小写）：%1").arg(ws.strName));
        }
        if (setBvIndex.contains(ws.nBvIndex)) {   // 20261005 ZJH 同一个 WS<g> 配两次
            // 20261031 ZJH 报出重复的序号与工位名
            return fail(pErr, QCoreApplication::translate("AlignConfig", "align.workstations 里 bvIndex 重复：%1（工位 %2）")
                                  .arg(ws.nBvIndex).arg(ws.strName));
        }
        setNames.insert(strKey);              // 20261005 ZJH 登记名字
        setBvIndex.insert(ws.nBvIndex);       // 20261005 ZJH 登记序号
        cfg.vecWorkstations.push_back(ws);    // 20261005 ZJH 收下
    }
    cfg.extra = in.extra();   // 20261005 ZJH 顶层未知键
    *pOut = cfg;              // 20261005 ZJH 全部合法，整体输出
    return true;              // 20261005 ZJH 成功
}

// 20261031 ZJH 把对位配置写成方案 JSON 的 align 段，什么都没配时写空对象
QJsonObject AlignConfig::toJson() const {
    const QJsonObject oSys = systemJson(system);   // 20261005 ZJH 系统级
    // 20261005 ZJH 与 fromJson(空对象) 对称：什么都没配时写空对象，方案据此不写 align 段
    if (vecWorkstations.isEmpty() && extra.isEmpty() && oSys == systemJson(AlignSystemConfig())) {
        return QJsonObject();   // 20261005 ZJH 空段
    }
    QJsonObject o = extra;                                      // 20261005 ZJH 先铺未知键
    o.insert(QStringLiteral("version"), kAlignConfigVersion);   // 20261005 ZJH 写本程序的格式版本
    o.insert(QStringLiteral("system"), oSys);                   // 20261005 ZJH 系统级
    QJsonArray arrWs;                                           // 20261005 ZJH 工位数组
    for (const AlignWorkstationConfig& ws : vecWorkstations) {  // 20261005 ZJH 逐个写
        arrWs.append(workstationJson(ws));                      // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("workstations"), arrWs);            // 20261005 ZJH 工位列表
    return o;   // 20261005 ZJH 返回
}

// 20261031 ZJH 按名字找工位，不分大小写，找不到返回空指针
const AlignWorkstationConfig* AlignConfig::workstation(const QString& strName) const {
    for (const AlignWorkstationConfig& ws : vecWorkstations) {                // 20261005 ZJH 线性找（≤ 6 个）
        if (ws.strName.compare(strName, Qt::CaseInsensitive) == 0) {          // 20261005 ZJH 不分大小写
            return &ws;                                                       // 20261005 ZJH 命中
        }
    }
    return nullptr;   // 20261005 ZJH 没有
}

// 20261031 ZJH 核对各工位引用的 PLC 通道与 Mark 节点在方案里都存在，第一处对不上就返回假并说原因
bool AlignConfig::checkReferences(const QHash<QString, QSet<QString>>& mapStationNodes, const QSet<QString>& setChannels,
                                  QString* pErr) const {
    for (const AlignWorkstationConfig& ws : vecWorkstations) {   // 20261005 ZJH 逐个工位
        if (ws.comm.strChannel.isEmpty()) {                      // 20261005 ZJH 没配通道：引擎起不来
            // 20261031 ZJH 报出工位名
            return fail(pErr, QCoreApplication::translate("AlignConfig", "对位工位 %1 没有配 PLC 通道（comm.channel）").arg(ws.strName));
        }
        if (!setChannels.contains(ws.comm.strChannel)) {         // 20261005 ZJH 通道名对不上方案 comm 段
            // 20261031 ZJH 报出工位名与引用的通道名
            return fail(pErr, QCoreApplication::translate("AlignConfig", "对位工位 %1 引用的 PLC 通道「%2」在方案的 comm 段里不存在")
                                  .arg(ws.strName, ws.comm.strChannel));
        }
        for (const AlignPositionConfig& pos : ws.vecPositions) {                       // 20261005 ZJH 逐个位置
            const AlignMarkRef* apRef[4] = {&pos.target, &pos.object, &pos.calib, &pos.virtualObject};   // 20261005 ZJH 四类 Mark（20261006 ZJH P2-3 加虚拟对象）
            for (int nRole = 0; nRole < 4; ++nRole) {                                  // 20261005 ZJH 0 目标 / 1 对象 / 2 标定 / 3 虚拟对象
                const QString& strNode = apRef[nRole]->strNode;                        // 20261005 ZJH 节点名
                if (strNode.isEmpty()) {                                               // 20261005 ZJH 这一类不做：不查
                    continue;                                                          // 20261005 ZJH 下一类
                }
                const auto it = mapStationNodes.constFind(pos.strStation);             // 20261005 ZJH 找工位
                if (it == mapStationNodes.constEnd()) {                                // 20261005 ZJH 工位不存在（被改名 / 删除）
                    // 20261031 ZJH 报出工位、位置、Mark 类别、节点与工位名
                    return fail(pErr, QCoreApplication::translate("AlignConfig", "对位工位 %1 位置 %2 的%3节点「%4」所在的工位「%5」在方案里不存在")
                                          .arg(ws.strName).arg(pos.nIndex).arg(roleName(nRole), strNode, pos.strStation));
                }
                if (!it.value().contains(strNode)) {                                   // 20261005 ZJH 节点不存在
                    // 20261031 ZJH 报出工位、位置、Mark 类别、节点与工位名
                    return fail(pErr, QCoreApplication::translate("AlignConfig", "对位工位 %1 位置 %2 的%3节点「%4」在工位「%5」里不存在")
                                          .arg(ws.strName).arg(pos.nIndex).arg(roleName(nRole), strNode, pos.strStation));
                }
            }
        }
    }
    return true;   // 20261005 ZJH 全部引用都对得上
}

// 20261031 ZJH 两两检查同一 PLC 上各工位的寄存器块与临时区是否互相踩到，返回告警文字表
QStringList AlignConfig::overlapWarnings(const QStringList& lstEndpointKeys) const {
    QStringList lst;                                   // 20261005 ZJH 告警表
    const int nCount = static_cast<int>(vecWorkstations.size());   // 20261005 ZJH 工位数
    const bool bByEndpoint = (lstEndpointKeys.size() == nCount);   // 20261005 ZJH 调用方给了每个工位的物理端点：按端点比（不管通道合没合）
    // 20261005 ZJH 工位 k 的分组键：给了端点用端点，否则用通道名（同一通道 = 同一 PLC）；空 = 没有 PLC，不参与比较
    const auto fnKey = [this, bByEndpoint, &lstEndpointKeys](int k) {
        return bByEndpoint ? lstEndpointKeys.at(k) : vecWorkstations.at(k).comm.strChannel;   // 20261005 ZJH 返回分组键
    };
    for (int i = 0; i < nCount; ++i) {                 // 20261005 ZJH 两两比较：外层
        const AlignWorkstationConfig& a = vecWorkstations.at(i);   // 20261005 ZJH 工位 a
        for (int j = 0; j < nCount; ++j) {             // 20261005 ZJH 内层（i≠j 两个方向都看：T 落进对方块是有向的）
            if (i == j) {                              // 20261005 ZJH 自己不比
                continue;                              // 20261005 ZJH 下一个
            }
            const AlignWorkstationConfig& b = vecWorkstations.at(j);   // 20261005 ZJH 工位 b
            if (fnKey(i).isEmpty() || fnKey(i) != fnKey(j)) {   // 20261005 ZJH 不同 PLC 不会撞
                continue;                              // 20261005 ZJH 下一个
            }
            const int nBa = a.comm.nRegAddress;        // 20261005 ZJH a 的基址
            const int nBb = b.comm.nRegAddress;        // 20261005 ZJH b 的基址
            // 20261005 ZJH 基址块重叠（无向：只在 i<j 时报一次）
            if (i < j && nBa < nBb + kBvMinStationWords && nBb < nBa + kBvMinStationWords) {
                // 20261031 ZJH 报出两个工位名与各自的基址块范围
                lst << QCoreApplication::translate("AlignConfig", "对位工位 %1 与 %2 的寄存器基址块重叠：[%3, %4) 与 [%5, %6)")
                           .arg(a.strName, b.strName).arg(nBa).arg(nBa + kBvMinStationWords).arg(nBb).arg(nBb + kBvMinStationWords);
            }
            // 20261005 ZJH a 的临时区 T 落进 b 的基址块（样例 WS0 T=200 与 WS1 B=200，07-Q-03）
            const int nTa = a.comm.areas.nTempAddr;    // 20261005 ZJH a 的临时区
            if (nTa >= nBb && nTa < nBb + kBvMinStationWords) {  // 20261031 ZJH a 的临时区地址在 b 的基址块范围内
                // 20261031 ZJH 报出 a 的临时区与 b 的基址块范围
                lst << QCoreApplication::translate("AlignConfig", "对位工位 %1 的临时区 %2 落在工位 %3 的基址块 [%4, %5) 里")
                           .arg(a.strName).arg(nTa).arg(b.strName).arg(nBb).arg(nBb + kBvMinStationWords);
            }
            // 20261005 ZJH 两个工位共用同一个临时区（样例 WS1 / WS2 都是 1000，07-Q-03；可能是有意的跨工位传数，只提示）
            if (i < j && nTa == b.comm.areas.nTempAddr) {
                // 20261031 ZJH 报出两个工位名与共用的临时区地址
                lst << QCoreApplication::translate("AlignConfig", "对位工位 %1 与 %2 共用临时区 %3").arg(a.strName, b.strName).arg(nTa);
            }
        }
    }
    return lst;   // 20261005 ZJH 返回告警（空 = 没有重叠）
}

}  // namespace quartz::align
