// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：导入 WS<g>/WorkStationConfig.xml（07 §5）——平台本体、中间平台、位置、
// 通信（CommParamInfo0 + CommOptionInfo + 平台选项里的通信项，含协议号 → 方案 comm 段通道的映射）、平台选项。
// BV 启动时的内联解析里各键都是可选的、缺了保留结构缺省（C-17，VBA:1905-1969），这里同口径；缺省值见 07 §5.3–§5.6 各表。
#include "BvImportInternal.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错与报告在产生处翻译
#include <QJsonArray>         // 原样保留
#include <QJsonDocument>      // 通道签名
#include <QRegularExpression>  // IP 地址格式
#include <algorithm>          // std::max / std::clamp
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

constexpr int kMaxRegAddress = 9999999;          // 20261005 ZJH PLC 字地址上限（与 align 段同口径）
constexpr int kMaxDelayMs = 600000;              // 20261005 ZJH 延时上限（ms）
constexpr double kMaxLength = 1.0e6;             // 20261005 ZJH 长度类上限（mm）
constexpr int kPcLinkBvMaxWords = 1000;          // 20261005 ZJH 基恩士上位链路单帧字数硬上限（KV 手册；与 04 通信的 KeyencePcLinkBv 同值）
constexpr int kBvDefaultRegAddress = 100;        // 20261005 ZJH BV 通信参数结构缺省的寄存器基址（vcSocketCommInfo / vcSerialCommInfo 构造）
constexpr int kBvDefaultSocketPort = 2000;       // 20261005 ZJH BV 网口参数结构缺省端口

// 20261005 ZJH 一个开关（非 0 即触发）：键名、说明
struct SwitchItem {
    const char* szKey;    // 20261005 ZJH BV 键名（也是报告标识）
    const char* szWhat;   // 20261005 ZJH 中文说明（QT_TRANSLATE_NOOP 登记，用时 translate）
};

// 20261005 ZJH 平台选项里 P1 不支持的开关（非 0 即不支持；10 章 §1.1 各期）。
// 20261007 ZJH P2 收口 m2：括号里的期次按 10 章 §1.1 / §3 订正（原来标「P2」而 P2 没做的几项改标实际期次；§1.1 没列的标「P3+，未排期」），
// 报告文案不再写「P1 不支持 / P1 不执行」
// 20261006 ZJH P2-2a：多目标对位（EnableMutiTarget）与居中基准（EnableAlignBenchCenter）已接进引擎，移出本表、在 readOptions 里读成有类型字段
// 20261006 ZJH P2-2b：跨 PC 目标（TargetInfoCommunicationModeInDifferentPC）与手动选点三项（ManualAfTarSearchFail / ManualAfObjSearchFail /
// SetVisionManualSearchToPLC）已接进引擎，同样移出本表、读成有类型字段
// 20261006 ZJH P2-3：目标与对象位置虚拟模式（EnableTargetAndObjectPositionVirtualMode）已接进引擎，移出本表、读成有类型字段
const SwitchItem kUnsupportedOptions[] = {
    // 20261031 ZJH 每项是一个 BV 键名与报告说明，开着即报不支持
    {"EnablePlatformFit", QT_TRANSLATE_NOOP("BvImport", "贴合轴（P6）")},
    {"SendMulAlignResult", QT_TRANSLATE_NOOP("BvImport", "对位一次发送多个结果（拾取多结果，P3）")},
    {"AlignAccordingToPickEnable", QT_TRANSLATE_NOOP("BvImport", "拾取按上料对位（P3）")},
    {"EnableCimDataSend", QT_TRANSLATE_NOOP("BvImport", "CIM 数据上传（P7）")},
    {"TarObjCamSepNoAxisCalib", QT_TRANSLATE_NOOP("BvImport", "分离相机像素映射（P6）")},
    {"TargetUseFixedVirtualCoordinates", QT_TRANSLATE_NOOP("BvImport", "目标虚拟坐标系（YD / XD 平台像素映射，P6）")},
    {"EnableAllPosCalibrate", QT_TRANSLATE_NOOP("BvImport", "同时标定多个位置（标定扩展，P6）")},
};

// 20261005 ZJH 平台选项里开着也照导、但 P1 不执行的开关（原样保留在 options.extra）。
// 20261007 ZJH P2 收口 m2：EnableAlignOffsetMarkByAera 移出本表——核过 BV 源码，它只控制对位信息页「分区域补偿设置」按钮的显隐
//（DlgVisionRunAlignInfo），运行期分区域补偿只看品种的 AlignOffsetByArea.Enable（vsXYDVisionAlign 对位计算处），Quartz 同此执行（D-216）
const SwitchItem kMarkedOptions[] = {
    // 20261031 ZJH 每项是一个 BV 键名与报告说明，开着只标记、原样保留不执行
    {"EnableOnlineOffset", QT_TRANSLATE_NOOP("BvImport", "实时在线补偿总开关（P5）")},
    {"FVALOnlineGrab", QT_TRANSLATE_NOOP("BvImport", "FVAL 对位中在线抓图（P5）")},
    {"BendDataTransmit", QT_TRANSLATE_NOOP("BvImport", "折弯坐标传递（P5）")},
    {"ObjMulSearchPosXYPD", QT_TRANSLATE_NOOP("BvImport", "XY+D 平台多位置拍照（P6）")},
    {"TargetAngleMulAlignerXYPD", QT_TRANSLATE_NOOP("BvImport", "目标角度多次对位（XYPD，P6）")},
    {"RecordCamFixMarkPos", QT_TRANSLATE_NOOP("BvImport", "拍照记录相机固定点（P3+，未排期）")},
    {"EnableMultiMarkMode", QT_TRANSLATE_NOOP("BvImport", "多标记点模式界面（P3+，未排期）")},
    {"EnableCalibrateCheckByAxisMoveOption", QT_TRANSLATE_NOOP("BvImport", "移动轴拍照验证标定（标定扩展，P6）")},
    {"EnableCalibrateCheckBySize", QT_TRANSLATE_NOOP("BvImport", "对象尺寸验证标定（标定扩展，P6）")},
    {"EnableRelevanceCheckBySize", QT_TRANSLATE_NOOP("BvImport", "目标尺寸验证关联（关联标定，P6）")},
    {"EnableCalibrateCheckByFixedTargetAligner", QT_TRANSLATE_NOOP("BvImport", "目标固定对位验证标定（标定扩展，P6）")},
    {"SaveCalibData", QT_TRANSLATE_NOOP("BvImport", "畸变校正与关联时存图（P6）")},
};

// 20261005 ZJH 读一个平台轴方向（XCType…）：平台轴只认 ±1（2 = 不动只用于相机轴与贴合轴，BV 会当 +1；A 阶段裁定拒绝）
bool readAxisDir(BvXmlIn& in, const QString& strKey, int* pnOut, QString* pErr) {
    int nValue = *pnOut;                                                                  // 20261005 ZJH 缺键保留结构缺省
    if (!in.readInt(strKey, BvKeyRule::Optional, INT_MIN, INT_MAX, &nValue, pErr)) return false;   // 20261005 ZJH 先按整数读
    if (nValue != 1 && nValue != -1) {                                                    // 20261005 ZJH 0、2 或别的值
        // 20261031 ZJH 报出出处与读到的值，说明平台轴只认正负 1
        return fail(pErr, QCoreApplication::translate("BvImport", "BV 配置值越界：%1 = %2（平台轴方向只认 1 / -1；2 = 不动只用于相机轴与贴合轴，BV 会把它当 +1）")
                              .arg(in.where(strKey)).arg(nValue));
    }
    *pnOut = nValue;   // 20261005 ZJH 输出
    return true;       // 20261005 ZJH 成功
}

// 20261005 ZJH 读平台本体 PlatInfo / 中间平台 PlatXYDInfo（缺键取 XYD 结构缺省 X=+1、Y=−1、D=−1、直驱、固定型、L=100，S-CFG-10）
bool readPlatformParam(Ctx& ctx, BvXmlIn& in, PlatformParam* pOut, QString* pErr) {
    PlatformParam p = *pOut;                                       // 20261005 ZJH 从调用方给的缺省起（类型、相机安装由平台表定）
    int nIgnoredType = 0;                                          // 20261005 ZJH PlatType：启动内联解析不校验它（C-17），逻辑平台恒 XYD
    // 20261031 ZJH 读进 PlatType 只为登记成已读，值只用来判要不要提示
    if (!in.readInt(QStringLiteral("PlatType"), BvKeyRule::Quiet, INT_MIN, INT_MAX, &nIgnoredType, pErr)) return false;
    if (nIgnoredType != 0) {                                       // 20261005 ZJH 文件里写了别的类型：BV 照样按 XYD 跑，提示一下
        // 20261031 ZJH 报告记一条告警，说明这个类型 BV 不认
        ctx.pReport->add(BvImportItemKind::Warning, in.where(QStringLiteral("PlatType")),
                         QCoreApplication::translate("BvImport", "PlatType = %1 被 BV 忽略（逻辑平台恒为 XYD，C-17）").arg(nIgnoredType));
    }
    if (!readAxisDir(in, QStringLiteral("XCType"), &p.sign.nX, pErr)) return false;   // 20261005 ZJH X 方向
    if (!readAxisDir(in, QStringLiteral("YCType"), &p.sign.nY, pErr)) return false;   // 20261005 ZJH Y 方向
    if (!readAxisDir(in, QStringLiteral("DCType"), &p.sign.nD, pErr)) return false;   // 20261005 ZJH D 方向
    int nDDrive = static_cast<int>(p.eDDrive);                     // 20261005 ZJH D 驱动的整数形
    if (!in.readInt(QStringLiteral("DDType"), BvKeyRule::Optional, 0, 1, &nDDrive, pErr)) return false;   // 20261005 ZJH 0 直驱 / 1 直线
    p.eDDrive = static_cast<DDriveType>(nDDrive);                  // 20261005 ZJH 范围已核
    int nDLine = static_cast<int>(p.eDLine);                       // 20261005 ZJH 直线驱动形式的整数形
    if (!in.readInt(QStringLiteral("DDLineType"), BvKeyRule::Optional, 0, 1, &nDLine, pErr)) return false;   // 20261005 ZJH 0 固定 / 1 滑动
    p.eDLine = static_cast<DDriveLineType>(nDLine);                // 20261005 ZJH 范围已核
    if (!in.readDouble(QStringLiteral("RLength"), BvKeyRule::Optional, 0.0, kMaxLength, &p.dRotationLength, pErr)) return false;   // 20261005 ZJH 臂长 mm
    *pOut = p;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 解析点分 IPv4（BV 用 Find('.') + _ttoi 宽松解析；这里严格：四段 0..255）
bool parseIpv4(const QString& strIp, QString* pOut) {
    static const QRegularExpression s_reIp(QStringLiteral(R"re(^\s*(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})\s*$)re"));   // 20261005 ZJH a.b.c.d
    const QRegularExpressionMatch m = s_reIp.match(strIp);   // 20261005 ZJH 匹配
    if (!m.hasMatch()) {                                     // 20261005 ZJH 格式不对
        return false;                                        // 20261005 ZJH 失败
    }
    QStringList lstParts;                                    // 20261005 ZJH 规范化后的四段
    for (int i = 1; i <= 4; ++i) {                           // 20261005 ZJH 逐段，边界 = 4 段
        const int nPart = m.captured(i).toInt();             // 20261005 ZJH 十进制
        if (nPart > 255) {                                   // 20261005 ZJH 越界
            return false;                                    // 20261005 ZJH 失败
        }
        lstParts << QString::number(nPart);                  // 20261005 ZJH 去掉前导零
    }
    *pOut = lstParts.join(QLatin1Char('.'));   // 20261005 ZJH 输出
    return true;                               // 20261005 ZJH 成功
}

// 20261005 ZJH 一个工位的通信读取结果（结构配置里的形态 + 传输层参数）
struct CommRead {
    AlignCommConfig comm;          // 20261005 ZJH align 段里的通信形态
    int nCommType = 0;             // 20261005 ZJH CommType：0 串口 / 1 网口 / 2 CCLink
    int nRegArea = 0;              // 20261005 ZJH RegDataTypeIndex：0 DM/D、1 EM/ZR、2 ZF
    int nDelayMs = 0;              // 20261005 ZJH 工位自己的 CommDelay
    // 20261005 ZJH 网口
    int nSocketType = -1;          // 20261005 ZJH SocketType：−1 未知 / 0 服务端 / 1 客户端（结构缺省 −1）
    QString strIp = QStringLiteral("0.0.0.0");   // 20261005 ZJH IP（结构缺省全 0）
    int nPort = kBvDefaultSocketPort;            // 20261005 ZJH IPPort
    // 20261005 ZJH 串口
    int nComPort = 0;              // 20261005 ZJH ComPort（0 起 → COM1）
    int nBaudRate = 9600;          // 20261005 ZJH BaudRate
    int nParity = 0;               // 20261005 ZJH Parity：0 无 / 1 奇 / 2 偶 / 3 标记 / 4 空格
    int nStopBits = 0;             // 20261005 ZJH StopBits：0 一位 / 1 一位半 / 2 两位
    int nByteSize = 8;             // 20261005 ZJH ByteSize
    QString strCommEnd;            // 20261005 ZJH CommEnd：空 / CR / CRLF
};

// 20261005 ZJH 读 CommParamInfo0（通用键 + CIM + 跨工位区 + 网口 / 串口参数）
bool readCommParam(Ctx& ctx, BvXmlIn& in, CommRead* pOut, QStringList* pUnsupported, QString* pErr) {
    CommRead r;                                    // 20261005 ZJH 结果
    AlignCommConfig& c = r.comm;                   // 20261005 ZJH 简写
    c.nProtocol = 0;                               // 20261005 ZJH BV 结构缺省协议 0（文本协议，P1 不支持）——不用 Quartz 新建工位的 65
    c.nRegAddress = kBvDefaultRegAddress;          // 20261005 ZJH BV 结构缺省基址 100（Quartz 结构缺省 0 与 BV 不同，这里按 BV）
    if (!in.readInt(QStringLiteral("CommType"), BvKeyRule::Optional, INT_MIN, INT_MAX, &r.nCommType, pErr)) return false;   // 20261005 ZJH 通信类型
    int nOrder = 0;                                // 20261005 ZJH CmdParamOrderType
    if (!in.readInt(QStringLiteral("CmdParamOrderType"), BvKeyRule::Optional, 0, 1, &nOrder, pErr)) return false;   // 20261005 ZJH 0 XYD / 1 YXD
    c.bOrderYxd = (nOrder == 1);                   // 20261005 ZJH YXD
    if (!in.readInt(QStringLiteral("ProtocolType"), BvKeyRule::Optional, 0, 9999, &c.nProtocol, pErr)) return false;   // 20261005 ZJH 协议号
    if (!in.readInt(QStringLiteral("RegDataTypeIndex"), BvKeyRule::Optional, 0, 2, &r.nRegArea, pErr)) return false;   // 20261005 ZJH 区序号 0..2
    bool bDouble = true;                           // 20261005 ZJH RegiterType（原拼写）：1 双字（缺省）
    // 20261031 ZJH 读字宽开关，缺键按双字并记报告
    if (!in.readBool(QStringLiteral("RegiterType"), BvKeyRule::Optional, &bDouble, pErr)) return false;
    c.eRegMode = bDouble ? BvRegMode::DoubleWord : BvRegMode::SingleWord;   // 20261005 ZJH 字宽
    if (!in.readBool(QStringLiteral("UseSpecialComm"), BvKeyRule::Optional, &c.bUseSpecialComm, pErr)) return false;   // 20261005 ZJH FCHK 特殊握手
    if (!in.readInt(QStringLiteral("MaxReadRegAddrNum"), BvKeyRule::Optional, 1, 9999, &c.nMaxReadRegs, pErr)) return false;    // 20261005 ZJH 单次读上限
    if (!in.readInt(QStringLiteral("MaxWriteRegAddrNum"), BvKeyRule::Optional, 1, 9999, &c.nMaxWriteRegs, pErr)) return false;  // 20261005 ZJH 单次写上限
    if (!in.readInt(QStringLiteral("QrDataRegAddr"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.areas.nQrDataAddr, pErr)) return false;   // 20261005 ZJH 二维码区
    if (!in.readInt(QStringLiteral("QrDataRegAddrNum"), BvKeyRule::Optional, 0, 9999, &c.nQrDataAddrNum, pErr)) return false;            // 20261005 ZJH 二维码区字数
    if (!in.readBool(QStringLiteral("HightLowerChange"), BvKeyRule::Optional, &c.bHighLowerChange, pErr)) return false;                 // 20261005 ZJH 高低字节交换（原拼写）
    if (!in.readInt(QStringLiteral("OnlineOffsetDataRegAddr"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.areas.nOnlineOffsetAddr, pErr)) return false;   // 20261005 ZJH 在线补偿区
    // 20261005 ZJH CIM 上传区地址（使能键原样留着，开着的在下面判不支持）
    {
        BvXmlIn inCim = in.sub(QStringLiteral("CimData"));   // 20261005 ZJH CIM 子段（缺失读空：全取缺省）
        BvAbsoluteAreas& a = c.areas;                        // 20261005 ZJH 简写
        if (!inCim.readInt(QStringLiteral("PlatformXYDAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimPlatformXydAddr, pErr)) return false;   // 20261005 ZJH 运动量
        if (!inCim.readInt(QStringLiteral("OffsetAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimOffsetAddr, pErr)) return false;             // 20261005 ZJH 补偿
        if (!inCim.readInt(QStringLiteral("XYDPrecisionAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimXydPrecisionAddr, pErr)) return false;  // 20261005 ZJH 精度
        if (!inCim.readInt(QStringLiteral("ProductTOLAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimProductTolAddr, pErr)) return false;     // 20261005 ZJH 标准差
        if (!inCim.readInt(QStringLiteral("CamExporseAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimCamExposureAddr, pErr)) return false;    // 20261005 ZJH 曝光（原拼写 Exporse）
        if (!inCim.readInt(QStringLiteral("ModelAngleLimitAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimModelAngleLimitAddr, pErr)) return false;   // 20261005 ZJH 夹角
        if (!inCim.readInt(QStringLiteral("ProductIndexAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimProductIndexAddr, pErr)) return false;       // 20261005 ZJH 产品序号
        if (!inCim.readInt(QStringLiteral("SoftwareVersionAddr"), BvKeyRule::Quiet, 0, kMaxRegAddress, &a.nCimSoftwareVersionAddr, pErr)) return false;   // 20261005 ZJH 软件版本
        if (inCim.peekInt(QStringLiteral("EnableCimDataSend"), 0) != 0) {   // 20261005 ZJH CIM 上传开着：PLC 能看到数据区不再更新（P7）
            // 20261031 ZJH 报告点名 CIM 上传不支持，并记进工位的不支持标识
            flagUnsupported(ctx, inCim.where(QStringLiteral("EnableCimDataSend")), QStringLiteral("CimData/EnableCimDataSend"),
                            QCoreApplication::translate("BvImport", "CIM 数据上传已启用，暂不支持（P7）"), pUnsupported);
        }
        BvXmlIn::keepRest(&c.extra, QStringLiteral("CimData"), inCim);   // 20261005 ZJH 使能键等原样
    }
    if (!in.readBool(QStringLiteral("EnableRWObj"), BvKeyRule::Optional, &c.bEnableRwObj, pErr)) return false;   // 20261005 ZJH 跨工位对象区
    if (!in.readInt(QStringLiteral("RWObjMode"), BvKeyRule::Optional, 0, 1, &c.nRwObjMode, pErr)) return false;  // 20261005 ZJH 0 写 / 1 读
    if (!in.readInt(QStringLiteral("RWObjAddr"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.areas.nRwObjAddr, pErr)) return false;   // 20261005 ZJH 地址
    if (!in.readBool(QStringLiteral("EnableReadCamAxis"), BvKeyRule::Optional, &c.bEnableReadCamAxis, pErr)) return false;            // 20261005 ZJH 读相机轴
    if (!in.readInt(QStringLiteral("ReadCamAxisAddr"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.areas.nCamAxisAddr, pErr)) return false;   // 20261005 ZJH 相机轴区
    // 20261006 ZJH P2-2a：扩展通信协议类型（可选键，缺省 0；vsVisionAlignDef.h:2156）。寄存器协议下 FTGC 只在它为 1 时取 nP4 作扩展号
    if (!in.readInt(QStringLiteral("ExProtocolType"), BvKeyRule::Quiet, 0, 100, &c.nExProtocolType, pErr)) return false;
    // 20261005 ZJH 传输参数：按 CommType 读网口或串口那一段（两段都在时另一段原样保留）
    if (r.nCommType == 1) {   // 20261005 ZJH 网口
        BvXmlIn inSock = in.sub(QStringLiteral("SocketCommInfo"));   // 20261005 ZJH 网口子段
        if (!inSock.readInt(QStringLiteral("SocketType"), BvKeyRule::Optional, INT_MIN, INT_MAX, &r.nSocketType, pErr)) return false;   // 20261005 ZJH 客户端 / 服务端
        QString strIpRaw = r.strIp;                                  // 20261005 ZJH IP 原文
        if (!inSock.readString(QStringLiteral("IP"), BvKeyRule::Optional, &strIpRaw, pErr)) return false;   // 20261005 ZJH IP
        if (!parseIpv4(strIpRaw, &r.strIp)) {                        // 20261005 ZJH 不是 a.b.c.d
            // 20261031 ZJH 报出出处与读到的原文
            return fail(pErr, QCoreApplication::translate("BvImport", "%1 的值「%2」不是 IPv4 地址（a.b.c.d）").arg(inSock.where(QStringLiteral("IP")), strIpRaw));
        }
        if (!inSock.readInt(QStringLiteral("IPPort"), BvKeyRule::Optional, 0, 65535, &r.nPort, pErr)) return false;   // 20261005 ZJH 端口
        if (!inSock.readString(QStringLiteral("CommEnd"), BvKeyRule::Quiet, &r.strCommEnd, pErr)) return false;       // 20261005 ZJH 结束符
        if (!inSock.readInt(QStringLiteral("RegAddress"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.nRegAddress, pErr)) return false;            // 20261005 ZJH 基址 B
        if (!inSock.readInt(QStringLiteral("TempRegAddress"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.areas.nTempAddr, pErr)) return false;    // 20261005 ZJH 临时区 T
        BvXmlIn::keepRest(&c.extra, QStringLiteral("SocketCommInfo"), inSock);   // 20261005 ZJH ListenNum、CmdEnd 等原样
    } else if (r.nCommType == 0) {   // 20261005 ZJH 串口
        BvXmlIn inSer = in.sub(QStringLiteral("SerialCommInfo"));    // 20261005 ZJH 串口子段
        if (!inSer.readInt(QStringLiteral("ComPort"), BvKeyRule::Optional, 0, 255, &r.nComPort, pErr)) return false;          // 20261005 ZJH 串口号（0 起）
        if (!inSer.readInt(QStringLiteral("BaudRate"), BvKeyRule::Optional, 1, 10000000, &r.nBaudRate, pErr)) return false;  // 20261005 ZJH 波特率
        if (!inSer.readInt(QStringLiteral("Parity"), BvKeyRule::Optional, 0, 4, &r.nParity, pErr)) return false;               // 20261005 ZJH 校验
        if (!inSer.readInt(QStringLiteral("StopBits"), BvKeyRule::Optional, 0, 2, &r.nStopBits, pErr)) return false;           // 20261005 ZJH 停止位
        if (!inSer.readInt(QStringLiteral("ByteSize"), BvKeyRule::Optional, 5, 8, &r.nByteSize, pErr)) return false;           // 20261005 ZJH 数据位
        if (!inSer.readString(QStringLiteral("CommEnd"), BvKeyRule::Quiet, &r.strCommEnd, pErr)) return false;                 // 20261005 ZJH 结束符
        if (!inSer.readInt(QStringLiteral("RegAddress"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.nRegAddress, pErr)) return false;            // 20261005 ZJH 基址 B
        if (!inSer.readInt(QStringLiteral("TempRegAddress"), BvKeyRule::Optional, 0, kMaxRegAddress, &c.areas.nTempAddr, pErr)) return false;    // 20261005 ZJH 临时区 T
        BvXmlIn::keepRest(&c.extra, QStringLiteral("SerialCommInfo"), inSer);    // 20261005 ZJH CmdEnd 等原样
    }
    const QJsonObject oRest = in.rest();                 // 20261005 ZJH 其余键（ExProtocolType、另一种传输段…）
    for (auto it = oRest.begin(); it != oRest.end(); ++it) {   // 20261005 ZJH 平铺进 comm.extra（BV 键名是 PascalCase，不会撞 align 段的 camelCase 键）
        c.extra.insert(it.key(), it.value());           // 20261005 ZJH 原样
    }
    *pOut = r;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

// 20261005 ZJH 由通信读取结果生成方案 comm 段的通道草稿（协议号映射，计划 P1-3「导入器」）。
// 不能映射的（协议、通信类型、套接字类型、区、校验位）记「不支持」并返回无效草稿
ChannelDraft makeChannel(Ctx& ctx, const QString& strWhere, const CommRead& r, QStringList* pUnsupported) {
    ChannelDraft d;                                  // 20261005 ZJH 结果（缺省无效）
    const int nProto = r.comm.nProtocol;             // 20261005 ZJH 协议号
    const bool bPcLink = (nProto == 65 || nProto == 62);   // 20261005 ZJH 基恩士上位链路（BV 口径方言 pcLinkBv）
    const bool bMc3e = (nProto == 34 || nProto == 36 || nProto == 64);   // 20261005 ZJH 三菱 MC 3E 二进制（64 = 基恩士走 MC 3E 二进制，QU-02）
    if (!bPcLink && !bMc3e) {                        // 20261005 ZJH 其余协议号（文本协议、Modbus、松下、横河、富士、CC-Link…）
        // 20261031 ZJH 报告点名协议号不支持，并记标识
        flagUnsupported(ctx, strWhere + QStringLiteral("/ProtocolType"), QStringLiteral("ProtocolType"),
                        QCoreApplication::translate("BvImport", "PLC 协议号 %1 不在 P1 范围（只支持 62 / 65 基恩士上位链路、34 / 36 / 64 MC 3E 二进制）").arg(nProto),
                        pUnsupported);
        return d;                                    // 20261005 ZJH 无通道
    }
    const bool bNeedSerial = (nProto == 62);         // 20261005 ZJH 62 是串口上位链路，其余是网口
    if (bNeedSerial && r.nCommType != 0) {           // 20261005 ZJH 协议与通信类型对不上：BV 按 CommType 开端口、按协议拼帧，行为未定义
        // 20261031 ZJH 报告点名串口协议配了非串口通信类型
        flagUnsupported(ctx, strWhere + QStringLiteral("/CommType"), QStringLiteral("CommType"),
                        QCoreApplication::translate("BvImport", "协议 62 是串口协议，通信类型却是 %1（应为 0 串口）").arg(r.nCommType), pUnsupported);
        return d;                                    // 20261005 ZJH 无通道
    }
    if (!bNeedSerial && r.nCommType != 1) {          // 20261005 ZJH 网口协议却不是网口（CC-Link 2 也在这里，X-44）
        // 20261031 ZJH 报告点名网口协议配了非网口通信类型
        flagUnsupported(ctx, strWhere + QStringLiteral("/CommType"), QStringLiteral("CommType"),
                        QCoreApplication::translate("BvImport", "协议 %1 是网口协议，通信类型却是 %2（应为 1 网口）").arg(nProto).arg(r.nCommType), pUnsupported);
        return d;                                    // 20261005 ZJH 无通道
    }
    if (!bNeedSerial && r.nSocketType != 1) {        // 20261005 ZJH 视觉当服务端（PLC 来连）或类型未知：Quartz 的主站通道只做客户端
        // 20261031 ZJH 报告点名套接字类型不是客户端
        flagUnsupported(ctx, strWhere + QStringLiteral("/SocketCommInfo/SocketType"), QStringLiteral("SocketType"),
                        QCoreApplication::translate("BvImport", "网口套接字类型 %1 不是客户端（1）：视觉当服务端或类型未知，暂不支持").arg(r.nSocketType),
                        pUnsupported);
        return d;                                    // 20261005 ZJH 无通道
    }
    // 20261005 ZJH 地址区（RegDataTypeIndex，05 §2.1 地址区表）：62/65 → DM / EM（ZF 不支持）；34 → D（ZR 不支持，R-008）；36/64 只有 D
    QString strPrefix;                               // 20261005 ZJH 区前缀
    if (bPcLink) {                                   // 20261005 ZJH 基恩士上位链路
        if (r.nRegArea == 0) strPrefix = QStringLiteral("DM");        // 20261005 ZJH 0 = DM
        else if (r.nRegArea == 1) strPrefix = QStringLiteral("EM");   // 20261005 ZJH 1 = EM（pcLinkBv 支持 DM / EM 两个区）
    } else if (r.nRegArea == 0) {                    // 20261005 ZJH MC 3E 的 0 区
        strPrefix = QStringLiteral("D");             // 20261005 ZJH D 区（34：0:D→A8；64：0:D→空串）
    }
    if (strPrefix.isEmpty()) {                       // 20261005 ZJH ZF（62/65 的 2）、ZR（34 的 1）或 36/64 的非 0：R-008 样例没用到，不补映射
        // 20261031 ZJH 报告点名寄存器区序号不支持
        flagUnsupported(ctx, strWhere + QStringLiteral("/RegDataTypeIndex"), QStringLiteral("RegDataTypeIndex"),
                        QCoreApplication::translate("BvImport", "协议 %1 的寄存器区序号 %2（ZF / ZR 区）暂不支持（R-008）").arg(nProto).arg(r.nRegArea), pUnsupported);
        return d;                                    // 20261005 ZJH 无通道
    }
    if (bNeedSerial) {                               // 20261005 ZJH 串口传输
        static const char* const s_aszParity[] = {"none", "odd", "even"};   // 20261005 ZJH BV 0/1/2 → Quartz 名字（3 标记 / 4 空格 Quartz 串口不支持）
        static const char* const s_aszStop[] = {"1", "1.5", "2"};           // 20261005 ZJH BV 0/1/2 → 1 / 1.5 / 2 位
        if (r.nParity > 2) {                         // 20261005 ZJH 标记 / 空格校验
            // 20261031 ZJH 报告点名校验方式不支持
            flagUnsupported(ctx, strWhere + QStringLiteral("/SerialCommInfo/Parity"), QStringLiteral("Parity"),
                            QCoreApplication::translate("BvImport", "串口校验 %1（标记 / 空格校验）暂不支持").arg(r.nParity), pUnsupported);
            return d;                                // 20261005 ZJH 无通道
        }
        d.transport.insert(QStringLiteral("type"), QStringLiteral("serial"));                              // 20261005 ZJH 串口
        d.transport.insert(QStringLiteral("port"), QStringLiteral("COM%1").arg(r.nComPort + 1));           // 20261005 ZJH BV 串口号从 0 起（界面 COM1..COM10）
        d.transport.insert(QStringLiteral("baudRate"), r.nBaudRate);                                       // 20261005 ZJH 波特率
        d.transport.insert(QStringLiteral("dataBits"), r.nByteSize);                                       // 20261005 ZJH 数据位
        d.transport.insert(QStringLiteral("parity"), QString::fromLatin1(s_aszParity[r.nParity]));         // 20261005 ZJH 校验（范围已核）
        d.transport.insert(QStringLiteral("stopBits"), QString::fromLatin1(s_aszStop[r.nStopBits]));       // 20261005 ZJH 停止位（范围已核）
        d.transport.insert(QStringLiteral("flowControl"), QStringLiteral("none"));                         // 20261005 ZJH BV 没有流控设置
        d.strDescribe = QStringLiteral("serial COM%1 %2").arg(r.nComPort + 1).arg(r.nBaudRate);            // 20261005 ZJH 描述
    } else {                                         // 20261005 ZJH 网口：36 强制 UDP，其余 TCP（BVA:30778-30787）
        const bool bUdp = (nProto == 36);            // 20261005 ZJH UDP
        d.transport.insert(QStringLiteral("type"), bUdp ? QStringLiteral("udp") : QStringLiteral("tcpClient"));   // 20261005 ZJH 传输类型
        d.transport.insert(QStringLiteral("host"), r.strIp);   // 20261005 ZJH 对端地址
        d.transport.insert(QStringLiteral("port"), r.nPort);   // 20261005 ZJH 对端端口
        d.strDescribe = QStringLiteral("%1 %2:%3").arg(bUdp ? QStringLiteral("udp") : QStringLiteral("tcpClient"), r.strIp).arg(r.nPort);   // 20261005 ZJH 描述
        if (r.strIp == QStringLiteral("0.0.0.0")) {   // 20261005 ZJH IP 缺失或全 0：BV 同样连不上
            // 20261031 ZJH 报告记一条告警，提醒把通道地址改成实际 PLC 地址
            ctx.pReport->add(BvImportItemKind::Warning, strWhere + QStringLiteral("/SocketCommInfo/IP"),
                             QCoreApplication::translate("BvImport", "PLC 地址是 0.0.0.0（缺失或未配置），BV 同样连不上，请在通道里改成实际地址"));
        }
    }
    if (bPcLink) {                                   // 20261005 ZJH 基恩士上位链路 BV 口径方言
        // 20261005 ZJH 结束符：CommEnd 写 CRLF 用 CRLF，其余（空 / CR）按 CR（R-007，待 QF-05 抓包确认）
        const bool bCrLf = (r.strCommEnd.trimmed().compare(QStringLiteral("CRLF"), Qt::CaseInsensitive) == 0);
        // 20261031 ZJH 结束符写了、却既不是 CR 也不是 CRLF：按 CR 并告警
        if (!r.strCommEnd.trimmed().isEmpty() && !bCrLf && r.strCommEnd.trimmed().compare(QStringLiteral("CR"), Qt::CaseInsensitive) != 0) {
            // 20261031 ZJH 报告记一条告警，带上读到的结束符原文
            ctx.pReport->add(BvImportItemKind::Warning, strWhere,
                             QCoreApplication::translate("BvImport", "通信结束符「%1」不认识，按 CR").arg(r.strCommEnd));
        }
        const int nWords = std::max(r.comm.nMaxReadRegs, r.comm.nMaxWriteRegs);   // 20261005 ZJH 单帧上限：读写上限取大（写由协议层按写上限分包）
        if (nWords > kPcLinkBvMaxWords) {            // 20261005 ZJH 超过 KV 硬上限
            // 20261031 ZJH 报告记一条告警，说明通道按协议上限截断
            ctx.pReport->add(BvImportItemKind::Warning, strWhere,
                             QCoreApplication::translate("BvImport", "单次读写上限 %1 超过基恩士上位链路的 %2 字，通道按 %2").arg(nWords).arg(kPcLinkBvMaxWords));
        }
        d.protocol.insert(QStringLiteral("type"), QStringLiteral("pcLinkBv"));                         // 20261005 ZJH 方言
        d.protocol.insert(QStringLiteral("terminator"), bCrLf ? QStringLiteral("CRLF") : QStringLiteral("CR"));   // 20261005 ZJH 结束符
        d.protocol.insert(QStringLiteral("maxWords"), std::clamp(nWords, 1, kPcLinkBvMaxWords));      // 20261005 ZJH 单帧字数
        d.protocol.insert(QStringLiteral("openLinkOnE1"), bNeedSerial);                               // 20261005 ZJH 串口 62 读应答 E1 时开链路
        d.strDescribe += QStringLiteral(", pcLinkBv, %1").arg(strPrefix);                             // 20261005 ZJH 描述
    } else {                                         // 20261005 ZJH MC 3E 二进制
        d.protocol.insert(QStringLiteral("type"), QStringLiteral("mc3e"));   // 20261005 ZJH 协议
        d.strDescribe += QStringLiteral(", mc3e, %1").arg(strPrefix);        // 20261005 ZJH 描述
    }
    d.strAddrPrefix = strPrefix;   // 20261005 ZJH 区前缀
    d.bValid = true;               // 20261005 ZJH 有通道
    return d;                      // 20261005 ZJH 返回
}

// 20261005 ZJH 读平台选项 PlatformOptionInfo（P1 用到的映射成有类型字段，其余原样进 options.extra；开关按表判不支持 / 标记）
bool readOptions(Ctx& ctx, BvXmlIn& in, AlignPlatformOptions* pOpt, AlignCommConfig* pComm, QStringList* pUnsupported, QString* pErr) {
    AlignPlatformOptions o;   // 20261005 ZJH 从结构缺省起（DEF:1228-1382，S-CFG-12）
    // 20261005 ZJH 补偿上限：不只是界面输入上限，FOFS 运行时也拿它判定（|值| > 上限即回失败，XVA:61966-61968）。
    // BV 界面只把 X 限为正数（IsStringPositiveNumerical），Y / D 用 IsStringNumerical 允许负数——负的 Y / D 是 BV 正规界面存得出来的，
    // 照原值导入（FOFS 照 BV 恒失败，PLC 看到的行为一致）并告警；X 为负界面存不出来，按「BV 配置值越界」拒绝（A 阶段裁定）
    if (!in.readDouble(QStringLiteral("OffsetMaxX"), BvKeyRule::Optional, 0.0, kMaxLength, &o.offsetMax.dX, pErr)) return false;
    // 20261031 ZJH Y 补偿上限，允许负值，缺键按缺省并记报告
    if (!in.readDouble(QStringLiteral("OffsetMaxY"), BvKeyRule::Optional, -kMaxLength, kMaxLength, &o.offsetMax.dY, pErr)) return false;
    // 20261031 ZJH D 补偿上限，允许负值，缺键按缺省并记报告
    if (!in.readDouble(QStringLiteral("OffsetMaxD"), BvKeyRule::Optional, -kMaxLength, kMaxLength, &o.offsetMax.dD, pErr)) return false;
    const struct { const char* szKey; double dValue; } aOffsetMax[] = {{"OffsetMaxY", o.offsetMax.dY}, {"OffsetMaxD", o.offsetMax.dD}};   // 20261005 ZJH 可负的两项
    for (const auto& item : aOffsetMax) {                                            // 20261005 ZJH 逐项看符号
        if (item.dValue < 0.0) {                                                     // 20261005 ZJH 负数：FOFS 恒失败
            // 20261031 ZJH 报告记一条告警，说明负的补偿上限会让 FOFS 恒失败
            ctx.pReport->add(BvImportItemKind::Warning, in.where(QString::fromLatin1(item.szKey)),
                             QCoreApplication::translate("BvImport", "补偿上限为负（%1）：BV 界面允许这样存，但 FOFS 判定 |值| > 上限恒成立，FOFS 恒回失败；照 BV 原值导入，请核对是否误填")
                                     .arg(item.dValue));
        }
    }
    // 20261005 ZJH 防撞上下限（缺省 ±5）：上限必须严格大于下限
    if (!in.readDouble(QStringLiteral("AxisMoveMaxX"), BvKeyRule::Optional, &o.moveLimit.dMaxX, pErr)) return false;
    // 20261031 ZJH Y 轴防撞上限
    if (!in.readDouble(QStringLiteral("AxisMoveMaxY"), BvKeyRule::Optional, &o.moveLimit.dMaxY, pErr)) return false;
    // 20261031 ZJH D 轴防撞上限
    if (!in.readDouble(QStringLiteral("AxisMoveMaxD"), BvKeyRule::Optional, &o.moveLimit.dMaxD, pErr)) return false;
    // 20261031 ZJH X 轴防撞下限
    if (!in.readDouble(QStringLiteral("AxisMoveMaxXLowerLimit"), BvKeyRule::Optional, &o.moveLimit.dMinX, pErr)) return false;
    // 20261031 ZJH Y 轴防撞下限
    if (!in.readDouble(QStringLiteral("AxisMoveMaxYLowerLimit"), BvKeyRule::Optional, &o.moveLimit.dMinY, pErr)) return false;
    // 20261031 ZJH D 轴防撞下限
    if (!in.readDouble(QStringLiteral("AxisMoveMaxDLowerLimit"), BvKeyRule::Optional, &o.moveLimit.dMinD, pErr)) return false;
    const double adMax[3] = {o.moveLimit.dMaxX, o.moveLimit.dMaxY, o.moveLimit.dMaxD};   // 20261005 ZJH 三轴上限
    const double adMin[3] = {o.moveLimit.dMinX, o.moveLimit.dMinY, o.moveLimit.dMinD};   // 20261005 ZJH 三轴下限
    const char* const aszAxis[3] = {"X", "Y", "D"};                                      // 20261005 ZJH 轴名
    for (int i = 0; i < 3; ++i) {                                                        // 20261005 ZJH 逐轴，边界 = 3 轴
        if (!(adMax[i] > adMin[i])) {                                                    // 20261005 ZJH 上限不大于下限：任何移动都判超限
            // 20261031 ZJH 报出出处与这一轴的上下限
            return fail(pErr, QCoreApplication::translate("BvImport", "BV 配置值越界：%1 的防撞上限 %2 必须大于下限 %3")
                                  .arg(in.where(QStringLiteral("AxisMoveMax%1").arg(QLatin1String(aszAxis[i])))).arg(adMax[i]).arg(adMin[i]));
        }
    }
    int nJudge = 0;   // 20261005 ZJH MoveLimitJudgeMode
    if (!in.readInt(QStringLiteral("MoveLimitJudgeMode"), BvKeyRule::Optional, 0, 1, &nJudge, pErr)) return false;   // 20261005 ZJH 0 上下限 / 1 UVWR
    o.moveLimit.eMode = static_cast<MoveLimitJudgeMode>(nJudge);   // 20261005 ZJH 范围已核
    if (nJudge == 1) {   // 20261005 ZJH UVWR 管控：BV 函数体整段注释、恒判不超限（X-50【兼】），照抄并明示
        // 20261031 ZJH 报告记一条告警，说明防撞形同关闭
        ctx.pReport->add(BvImportItemKind::Warning, in.where(QStringLiteral("MoveLimitJudgeMode")),
                         QCoreApplication::translate("BvImport", "MoveLimitJudgeMode = 1（UVWR 管控）：BV 恒判不超限（X-50），照抄，防撞形同关闭"));
    }
    // 20261005 ZJH 对位与标定开关
    if (!in.readBool(QStringLiteral("AlignOneTime"), BvKeyRule::Optional, &o.bAlignOneTime, pErr)) return false;               // 20261005 ZJH 一次对位
    if (!in.readBool(QStringLiteral("EnableAlignAfterSearch"), BvKeyRule::Optional, &o.bAlignAfterSearch, pErr)) return false;  // 20261005 ZJH 拍完即对位
    if (!in.readBool(QStringLiteral("OneAlignPrecision"), BvKeyRule::Optional, &o.bOneAlignPrecision, pErr)) return false;     // 20261005 ZJH 一次对位精度
    if (!in.readBool(QStringLiteral("AutoCopyCalibData"), BvKeyRule::Optional, &o.bAutoCopyCalibData, pErr)) return false;     // 20261005 ZJH 标定自动复制
    if (!in.readBool(QStringLiteral("CalibSendRelativePos"), BvKeyRule::Optional, &o.calibMove.bSendRelative, pErr)) return false;   // 20261005 ZJH 标定发相对量
    if (!in.readBool(QStringLiteral("CalibrateChangeXDirection"), BvKeyRule::Optional, &o.calibMove.bChangeX, pErr)) return false;   // 20261005 ZJH 标定 X 取反
    if (!in.readBool(QStringLiteral("CalibrateChangeYDirection"), BvKeyRule::Optional, &o.calibMove.bChangeY, pErr)) return false;   // 20261005 ZJH 标定 Y 取反
    if (!in.readBool(QStringLiteral("CalibrateChangeDDirection"), BvKeyRule::Optional, &o.calibMove.bChangeD, pErr)) return false;   // 20261005 ZJH 标定 D 取反
    int nAutoCalib = 0;   // 20261005 ZJH TargetAutoCalibAlignMode
    if (!in.readInt(QStringLiteral("TargetAutoCalibAlignMode"), BvKeyRule::Optional, 0, 2, &nAutoCalib, pErr)) return false;   // 20261005 ZJH 0..2
    o.eTargetAutoCalib = static_cast<TargetAutoCalibAlignMode>(nAutoCalib);   // 20261005 ZJH 范围已核
    // 20261005 ZJH 拍照设置
    if (!in.readBool(QStringLiteral("AskStagePosEachMove"), BvKeyRule::Optional, &o.bAskStagePosEachMove, pErr)) return false;  // 20261005 ZJH 移动前读轴位（缺省 1）
    if (!in.readBool(QStringLiteral("TargetPosSame"), BvKeyRule::Optional, &o.bTargetPosSame, pErr)) return false;             // 20261005 ZJH 目标位置一致
    if (!in.readBool(QStringLiteral("ObjectPosSame"), BvKeyRule::Optional, &o.bObjectPosSame, pErr)) return false;             // 20261005 ZJH 对象位置一致
    if (!in.readBool(QStringLiteral("EnableSearchShutter"), BvKeyRule::Optional, &o.bSearchShutter, pErr)) return false;       // 20261005 ZJH 按模板切曝光
    if (!in.readBool(QStringLiteral("EnableSearchTimes"), BvKeyRule::Optional, &o.bSearchRetry, pErr)) return false;           // 20261005 ZJH 失败重拍
    if (!in.readInt(QStringLiteral("SearchTimes"), BvKeyRule::Optional, 1, kAlignMaxSearchTimes, &o.nSearchTimes, pErr)) return false;   // 20261005 ZJH 重拍次数 [1,10]（C-07）
    if (!in.readBool(QStringLiteral("SaveAlignPos"), BvKeyRule::Optional, &o.bSaveAlignPos, pErr)) return false;               // 20261005 ZJH 落盘 SearchData（缺省 1）
    if (!in.readBool(QStringLiteral("EnableSearchCindidate"), BvKeyRule::Optional, &o.bSearchCandidate, pErr)) return false;   // 20261005 ZJH 候补定位（原拼写）
    if (!in.readBool(QStringLiteral("ExeObjectCheckModeWhenAlign"), BvKeyRule::Optional, &o.bExeObjectCheckWhenAlign, pErr)) return false;   // 20261005 ZJH 对象检查只在对位时
    if (!in.readBool(QStringLiteral("ExeTargetCheckModeWhenAlign"), BvKeyRule::Optional, &o.bExeTargetCheckWhenAlign, pErr)) return false;   // 20261005 ZJH 目标检查只在对位时
    if (!in.readBool(QStringLiteral("BenchTarget"), BvKeyRule::Optional, &o.bBenchTarget, pErr)) return false;                 // 20261005 ZJH 保留目标基准（缺省 1，C-05）
    if (!in.readBool(QStringLiteral("BenchObject"), BvKeyRule::Optional, &o.bBenchObject, pErr)) return false;                 // 20261005 ZJH 保留对象基准（缺省 0）
    // 20261005 ZJH P2 / P3 才用、07-R-20 列了结构缺省的几项（缺键取结构缺省并记报告；BV 启动路径同样是「if (FindElem) 读」）
    if (!in.readDouble(QStringLiteral("RePickOffsetMaxX"), BvKeyRule::Optional, &o.vRePickOffsetMax.dX, pErr)) return false;     // 20261005 ZJH 重复拾取判定 X（px，缺省 10）
    if (!in.readDouble(QStringLiteral("RePickOffsetMaxY"), BvKeyRule::Optional, &o.vRePickOffsetMax.dY, pErr)) return false;     // 20261005 ZJH 重复拾取判定 Y（px，缺省 10）
    if (!in.readDouble(QStringLiteral("CalibrateCheckAxisMoveRangeX"), BvKeyRule::Optional, &o.calibCheckRange.dX, pErr)) return false;   // 20261005 ZJH 验证标定范围 X（缺省 2.0）
    if (!in.readDouble(QStringLiteral("CalibrateCheckAxisMoveRangeY"), BvKeyRule::Optional, &o.calibCheckRange.dY, pErr)) return false;   // 20261005 ZJH 范围 Y
    if (!in.readDouble(QStringLiteral("CalibrateCheckAxisMoveRangeD"), BvKeyRule::Optional, &o.calibCheckRange.dD, pErr)) return false;   // 20261005 ZJH 范围 D
    if (!in.readBool(QStringLiteral("ObjectSearchExProduct"), BvKeyRule::Optional, &o.bObjectSearchExProduct, pErr)) return false;   // 20261005 ZJH 扩展三项（缺省 1）
    // 20261031 ZJH 目标拍照扩展品种
    if (!in.readBool(QStringLiteral("TargetSearchExProduct"), BvKeyRule::Optional, &o.bTargetSearchExProduct, pErr)) return false;
    // 20261031 ZJH 对位扩展品种
    if (!in.readBool(QStringLiteral("AlignExProduct"), BvKeyRule::Optional, &o.bAlignExProduct, pErr)) return false;
    // 20261006 ZJH P2-2a 接线的两项（结构缺省 0；DEF:1137 起，「if (FindElem) 读」）
    if (!in.readBool(QStringLiteral("EnableMutiTarget"), BvKeyRule::Optional, &o.bEnableMultiTarget, pErr)) return false;            // 20261006 ZJH 多目标对位（原拼写）
    if (!in.readBool(QStringLiteral("EnableAlignBenchCenter"), BvKeyRule::Optional, &o.bEnableAlignBenchCenter, pErr)) return false;   // 20261006 ZJH 居中基准对位
    // 20261006 ZJH P2-2b 接线的四项（结构缺省 0；VBA:3690-3695 等「if (FindElem) 读」）。跨 PC 模式 BV 不核范围（0 / 1 / 2 以外的值按 0 走），
    // 这里按 A 阶段裁定越界拒绝并点名，免得导入后现场以为开着跨 PC 而实际按本机目标跑
    if (!in.readInt(QStringLiteral("TargetInfoCommunicationModeInDifferentPC"), BvKeyRule::Optional, 0, 2, &o.nTarInfoCommModeInDiffPc, pErr)) return false;   // 20261006 ZJH 跨 PC 目标
    if (!in.readBool(QStringLiteral("ManualAfTarSearchFail"), BvKeyRule::Optional, &o.bManualAfTarSearchFail, pErr)) return false;   // 20261006 ZJH 目标失败手动选点
    if (!in.readBool(QStringLiteral("ManualAfObjSearchFail"), BvKeyRule::Optional, &o.bManualAfObjSearchFail, pErr)) return false;   // 20261006 ZJH 对象失败手动选点
    if (!in.readBool(QStringLiteral("SetVisionManualSearchToPLC"), BvKeyRule::Optional, &o.bSetVisionManualSearchToPlc, pErr)) return false;   // 20261006 ZJH 手动选点通知 PLC
    // 20261006 ZJH P2-3 位置虚拟总开关（结构缺省 0，VBA:4146-4150「if (FindElem) 读」）
    if (!in.readBool(QStringLiteral("EnableTargetAndObjectPositionVirtualMode"), BvKeyRule::Optional, &o.bPositionVirtualMode, pErr)) return false;
    // 20261005 ZJH 平台选项里的通信项（进 comm）
    if (!in.readBool(QStringLiteral("ReadWriteAxisPosWithCmd"), BvKeyRule::Optional, &pComm->bCombined, pErr)) return false;   // 20261005 ZJH 合帧
    if (!in.readBool(QStringLiteral("VisionOnLineStatus"), BvKeyRule::Optional, &pComm->bVisionOnlineStatus, pErr)) return false;   // 20261005 ZJH 视觉在线状态
    // 20261005 ZJH RePlcSymbol 缺键 BV 显式给 2、RePlcSymbolFTOC 给 0（VBA:4287-4306，S-CFG-12）；取值越界按 A 阶段裁定拒绝
    pComm->nRePlcSymbol = 2;       // 20261005 ZJH BV 显式缺省
    pComm->nRePlcSymbolFtoc = 0;   // 20261005 ZJH BV 显式缺省
    if (!in.readInt(QStringLiteral("RePlcSymbol"), BvKeyRule::Optional, 2, 3, &pComm->nRePlcSymbol, pErr)) return false;          // 20261005 ZJH {2,3}
    if (!in.readInt(QStringLiteral("RePlcSymbolFTOC"), BvKeyRule::Optional, 0, 1, &pComm->nRePlcSymbolFtoc, pErr)) return false;  // 20261005 ZJH {0,1}
    // 20261005 ZJH 不支持 / 标记的开关（只看不登记：原值留在 extra 里）
    for (const SwitchItem& sw : kUnsupportedOptions) {                         // 20261005 ZJH 不支持表
        const QString strKey = QString::fromLatin1(sw.szKey);                  // 20261005 ZJH 键名
        if (in.peekInt(strKey, 0) != 0) {                                      // 20261005 ZJH 开着
            // 20261031 ZJH 报告点名开关不支持，并记进工位的不支持标识
            flagUnsupported(ctx, in.where(strKey), strKey,
                            QCoreApplication::translate("BvImport", "%1已启用，暂不支持").arg(QCoreApplication::translate("BvImport", sw.szWhat)), pUnsupported);
        }
    }
    for (const SwitchItem& sw : kMarkedOptions) {                              // 20261005 ZJH 标记表
        const QString strKey = QString::fromLatin1(sw.szKey);                  // 20261005 ZJH 键名
        if (in.peekInt(strKey, 0) != 0) {                                      // 20261005 ZJH 开着
            // 20261031 ZJH 报告记一条已原样保留、暂不执行
            flagMarked(ctx, in.where(strKey), strKey,
                       QCoreApplication::translate("BvImport", "%1已启用：原样保留，暂不执行").arg(QCoreApplication::translate("BvImport", sw.szWhat)));
        }
    }
    // 20261007 ZJH P2 收口 m2（D-216）：分区域补偿的平台选项开关——BV 运行期不看它（只控制对位信息页「分区域补偿设置」按钮的显隐），
    // 分区域补偿只看品种的分区域补偿开关；照导、原样保留，说清楚它不影响运行
    {
        const QString strKey = QStringLiteral("EnableAlignOffsetMarkByAera");   // 20261007 ZJH 键名（原拼写）
        if (in.peekInt(strKey, 0) != 0) {                                        // 20261007 ZJH 开着
            // 20261031 ZJH 报告记一条已保留，说明它不影响运行
            flagMarked(ctx, in.where(strKey), strKey,
                       QCoreApplication::translate("BvImport", "分区域补偿设置按钮开关已启用：BV 里它只控制对位信息页「分区域补偿设置」按钮显不显示，"
                                                               "运行期分区域补偿只看品种的分区域补偿开关（Quartz 同此执行）；原样保留"));
        }
    }
    o.extra = in.rest();   // 20261005 ZJH 其余键原样（相对补偿上限、UVWR 限位、拾取 / 点胶 / 扩展、界面开关…，P2+ 接手直接用）
    *pOpt = o;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

}  // namespace

// 20261031 ZJH 通道草稿的签名：传输、帧、区三者相同的草稿签名相同，编排层据此合并共用通道
QString ChannelDraft::signature() const {
    QJsonObject o;                                              // 20261005 ZJH 签名对象：传输 + 帧 + 区
    o.insert(QStringLiteral("t"), transport);                   // 20261005 ZJH 传输
    o.insert(QStringLiteral("p"), protocol);                    // 20261005 ZJH 帧
    o.insert(QStringLiteral("a"), strAddrPrefix);               // 20261005 ZJH 区
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));   // 20261005 ZJH 紧凑 JSON（键有序，同内容同签名）
}

// 20261031 ZJH 读一个工位的 WorkStationConfig.xml：平台、中间平台、位置、通信、平台选项，并生成通道草稿
bool readWorkstation(Ctx& ctx, const SystemInfo& sys, const PlatformRow& row, AlignWorkstationConfig* pWs, ChannelDraft* pChannel,
                     QString* pErr) {
    const QString strRel = row.wsDir() + QStringLiteral("/WorkStationConfig.xml");   // 20261005 ZJH 工位配置文件
    BvXmlNode root;                                                                    // 20261005 ZJH 元素树
    bool bExists = false;                                                              // 20261005 ZJH 在不在
    if (!bvLoadXmlFile(ctx.abs(strRel), &root, &bExists, pErr)) return false;          // 20261005 ZJH 坏文件报错
    if (!bExists) {   // 20261005 ZJH 没有工位配置：BV 会弹框问是否新建缺省配置（选否就退出），不导入
        // 20261031 ZJH 报出缺失的工位配置文件
        return fail(pErr, QCoreApplication::translate("BvImport", "%1 不存在（平台表里有这个工位；BV 此时会弹框问是否新建缺省工位配置），不导入").arg(strRel));
    }
    if (root.strTag != QStringLiteral("WorkStationConfig")) {   // 20261005 ZJH 根元素不对：BV 同样按「文件不在」处理
        // 20261031 ZJH 报出根元素名不对
        return fail(pErr, QCoreApplication::translate("BvImport", "%1：根元素是 %2，应为 WorkStationConfig").arg(strRel, root.strTag));
    }
    BvXmlIn in(&root, strRel, QStringLiteral("WorkStationConfig"), ctx.pReport);   // 20261005 ZJH 读取器
    AlignWorkstationConfig ws;                                                       // 20261005 ZJH 结果
    QStringList lstUnsupported = row.lstUnsupported;                                 // 20261005 ZJH 不支持项（平台表那一行带过来的先算上）
    ws.strName = row.wsDir();                                                        // 20261005 ZJH 工位名 = BV 目录名 WS<g>（也是运行数据目录名）
    ws.nBvIndex = row.nGlobal;                                                       // 20261005 ZJH g
    // 20261005 ZJH 显示名：启用自定义名取 Config.xml 的 PlatformCustomName<j+1>，否则平台表的 PlatformName
    ws.strDisplayName = (sys.bCustomNameEnable && row.nInSystem < sys.lstCustomNames.size()) ? sys.lstCustomNames.at(row.nInSystem) : row.strName;
    ws.nPositionNum = row.nPosNum;                                                   // 20261005 ZJH 位置数
    ws.nCameraNum = row.nCamNum;                                                     // 20261005 ZJH 相机数
    ws.bTargetObjectSeparate = row.bSeparate;                                        // 20261005 ZJH 分离
    ws.eTargetMove = static_cast<TargetMoveType>(row.nTargetMove);                   // 20261005 ZJH 目标随平台（范围已核）
    ws.bShareCamSystem = row.bShareCam;                                              // 20261005 ZJH 共享相机
    ws.bProductFaChd = row.bFaChd;                                                   // 20261005 ZJH 大小品种
    ws.nCalibExtensionNum = row.extensionNum();                                      // 20261005 ZJH 生效扩展数
    // 20261005 ZJH 平台本体 PlatInfo（对位工具翻号用）：逻辑平台恒 XYD，相机安装取平台表
    {
        BvXmlIn inPlat = in.sub(QStringLiteral("PlatInfo"));                         // 20261005 ZJH 子段（缺失读空：全取结构缺省）
        ws.platform.eType = PlatformType::XYD;                                       // 20261005 ZJH 逻辑平台恒 XYD（m_ePlatformType 不持久化）
        ws.platform.eCam = static_cast<CamPlatformType>(row.nCamPlatType);           // 20261005 ZJH 相机安装（范围已核）
        if (!readPlatformParam(ctx, inPlat, &ws.platform, pErr)) return false;       // 20261005 ZJH 读方向、驱动、臂长
        ws.platformExtra = inPlat.rest();                                            // 20261005 ZJH 未知键原样
    }
    // 20261005 ZJH 中间平台（通信层换算用，与平台本体的 D 方向可以相反，QF-03）：XYD 读 PlatXYDInfo，其余类型整段原样（P6）
    ws.midPlatform.eType = static_cast<PlatformType>(row.nMidType);                  // 20261005 ZJH 类型取平台表（范围已核）
    if (row.nMidType == 0) {                                                         // 20261005 ZJH XYD 中间平台
        BvXmlIn inMid = in.sub(QStringLiteral("PlatXYDInfo"));                       // 20261005 ZJH 子段
        if (!readPlatformParam(ctx, inMid, &ws.midPlatform, pErr)) return false;     // 20261005 ZJH 读
        ws.midPlatform.eType = PlatformType::XYD;                                    // 20261005 ZJH readPlatformParam 不改类型；再写一次以示明确
        ws.midPlatformExtra = inMid.rest();                                          // 20261005 ZJH 未知键原样
    } else {                                                                         // 20261005 ZJH UVW 等：对应的 Plat*Info 段整段原样（P6 才解析）
        for (const BvXmlNode& child : root.vecChildren) {                            // 20261005 ZJH 找 Plat…Info 段
            // 20261031 ZJH 名字形如 Plat…Info、且不是平台本体与 XYD 中间平台那两段
            if (child.strTag.startsWith(QStringLiteral("Plat")) && child.strTag.endsWith(QStringLiteral("Info"))
                && child.strTag != QStringLiteral("PlatInfo") && child.strTag != QStringLiteral("PlatXYDInfo")) {
                in.find(child.strTag);                                               // 20261005 ZJH 登记为已读（不再进工位 extra）
                ws.midPlatformExtra.insert(child.strTag, bvXmlToJson(child));        // 20261005 ZJH 原样进中间平台 extra
            }
        }
    }
    // 20261005 ZJH 位置：PosInfo<k>{PosEnable, CamIndex}（位置 → 相机）与 CamDisp<k>（镜像、旋转、Gamma…，原样进位置 extra）。
    // BV 读这两段时，CPosInfo posInfo 与 ImageRoi imageROI 都声明在循环外、逐位置复用（VBA:3182-3210、3218-3320，与 X-97 同型）：
    //   · PosInfo<k> 段在而 CamIndex 缺：沿用上一个「段在」的位置读到的相机号（第一个为结构缺省 0）；
    //     PosInfo<k> 整段缺：这个位置是 resize 出来的结构缺省（相机 0），不沿用；
    //   · CamDisp<k> 段在而 MH / MV / R / 十字线 / 预处理各键缺：沿用上一位置；Gamma 两键缺失 BV 显式给缺省（照原样不补）；
    //     整段缺：结构缺省，不沿用。沿用来的值补进 bvCamDisp 并记一条报告，引擎照 bvCamDisp 做取图变换时拿到的就是 BV 的生效值
    {
        BvXmlIn inPos = in.sub(QStringLiteral("PosInfo"));                           // 20261005 ZJH 位置映射段
        BvXmlIn inDisp = in.sub(QStringLiteral("CamDisp"));                          // 20261005 ZJH 显示 / 预处理段
        int nCarriedCam = 0;                                                         // 20261005 ZJH BV 复用对象 posInfo 的相机号（构造缺省 0）
        QJsonObject oDispCarry;                                                      // 20261005 ZJH BV 复用对象 imageROI 里会被沿用的键（读到过才有）
        // 20261031 ZJH 跨位置沿用的显示与预处理键
        static const char* const s_aszCarriedDispKeys[] = {"MH", "MV", "R", "CrossVisible", "CrossX", "CrossY", "UsePreProcessParam",
                                                          "MorphType", "MorphStructType", "CustomCoreWidth", "CustomCoreHeight"};   // 20261005 ZJH 「if (FindElem) 读」形式的键
        for (int k = 0; k < ws.nPositionNum; ++k) {                                  // 20261005 ZJH 逐个位置，边界 = 位置数
            AlignPositionConfig pos;                                                 // 20261005 ZJH 一个位置
            pos.nIndex = k;                                                          // 20261005 ZJH 位置号
            bool bPosFound = false;                                                  // 20261005 ZJH PosInfo<k> 段在不在
            BvXmlIn inOne = inPos.sub(QStringLiteral("PosInfo%1").arg(k), &bPosFound);   // 20261005 ZJH PosInfo<k>
            if (!inOne.readBool(QStringLiteral("PosEnable"), BvKeyRule::Optional, &pos.bEnabled, pErr)) return false;   // 20261005 ZJH 位置使能（BV 运行时不用；Quartz 缺省 1）
            if (bPosFound) {                                                         // 20261005 ZJH 段在：缺 CamIndex 沿用上一位置
                // 20261031 ZJH 本位置缺相机号时，报告里注明是沿用上一位置
                inOne.setDefaultHint(QCoreApplication::translate("BvImport", "沿用上一位置的相机号（BV 读 PosInfo 时 posInfo 跨位置复用）"));
                pos.nCamIndex = nCarriedCam;                                         // 20261005 ZJH 从复用对象的值起
                if (!inOne.readInt(QStringLiteral("CamIndex"), BvKeyRule::Optional, 0, ws.nCameraNum - 1, &pos.nCamIndex, pErr)) return false;   // 20261005 ZJH 相机号
                nCarriedCam = pos.nCamIndex;                                         // 20261005 ZJH 更新复用对象（下一个段在的位置从这里起）
            } else {                                                                 // 20261005 ZJH 整段缺：结构缺省相机 0（不沿用）
                if (!inOne.readInt(QStringLiteral("CamIndex"), BvKeyRule::Optional, 0, ws.nCameraNum - 1, &pos.nCamIndex, pErr)) return false;   // 20261005 ZJH 记缺省
            }
            BvXmlIn::keepRest(&pos.extra, QStringLiteral("bvPosInfo"), inOne);       // 20261005 ZJH 其余键原样
            const BvXmlNode* pDisp = inDisp.find(QStringLiteral("CamDisp%1").arg(k));   // 20261005 ZJH CamDisp<k>
            if (pDisp != nullptr) {                                                  // 20261005 ZJH 有：进位置 extra（取图变换由引擎实现时用）
                const QString strDispWhere = strRel + QLatin1Char('#') + inDisp.pathOf(QStringLiteral("CamDisp%1").arg(k));   // 20261005 ZJH 出处
                QJsonObject oDisp = bvXmlToJson(*pDisp).toObject();                  // 20261005 ZJH 原文
                QStringList lstFilled;                                               // 20261005 ZJH 从上一位置沿用补上的键
                for (const char* szKey : s_aszCarriedDispKeys) {                     // 20261005 ZJH 逐个会被沿用的键
                    const QString strKey = QString::fromLatin1(szKey);               // 20261005 ZJH 键名
                    if (oDisp.contains(strKey)) {                                    // 20261005 ZJH 本位置写了：更新复用对象
                        oDispCarry.insert(strKey, oDisp.value(strKey));              // 20261031 ZJH 记下最新值，供后面缺这个键的位置沿用
                    } else if (oDispCarry.contains(strKey)) {                        // 20261005 ZJH 没写、前面读到过：BV 的生效值是沿用来的
                        oDisp.insert(strKey, oDispCarry.value(strKey));              // 20261005 ZJH 补上生效值
                        lstFilled << strKey;                                         // 20261005 ZJH 记一笔
                    }
                }
                if (!lstFilled.isEmpty()) {                                          // 20261005 ZJH 有沿用：报告里说清楚
                    // 20261031 ZJH 报告记一条缺省，列出沿用补上的键
                    ctx.pReport->add(BvImportItemKind::Defaulted, strDispWhere,
                                     QCoreApplication::translate("BvImport", "缺 %1：沿用上一位置的值（BV 读 CamDisp 时 imageROI 跨位置复用），已补进 bvCamDisp")
                                             .arg(lstFilled.join(QStringLiteral(", "))));
                }
                pos.extra.insert(QStringLiteral("bvCamDisp"), oDisp);                // 20261005 ZJH 原文 + 沿用补上的生效值
                // 20261007 ZJH P2-4b（D-087 订正）：镜像 / 旋转 / 预处理改为支持——组合根导入把 bvCamDisp 的生效值（含沿用来的）写成
                // 位置工位里定位节点的取图变换参数（值的校验与越界告警也在那里，R-118），这里不再告警
            }
            ws.vecPositions.push_back(pos);                                          // 20261005 ZJH 收下
        }
        BvXmlIn::keepRest(&ws.extra, QStringLiteral("bvPosInfo"), inPos);            // 20261005 ZJH 多出来的 PosInfo<k>（k ≥ 位置数）原样
        BvXmlIn::keepRest(&ws.extra, QStringLiteral("bvCamDisp"), inDisp);           // 20261005 ZJH 多出来的 CamDisp<k> 原样
    }
    // 20261005 ZJH 通信：CommParamInfo0 + CommOptionInfo
    CommRead cr;                                                                     // 20261005 ZJH 通信读取结果
    {
        BvXmlIn inComm = in.sub(QStringLiteral("CommParamInfo0"));                   // 20261005 ZJH 主通信口（缺失读空：全取 BV 结构缺省 → 协议 0 不支持）
        if (!readCommParam(ctx, inComm, &cr, &lstUnsupported, pErr)) return false;                    // 20261005 ZJH 读
        BvXmlIn inOpt = in.sub(QStringLiteral("CommOptionInfo"));                    // 20261005 ZJH 工位级通信选项
        if (!inOpt.readBool(QStringLiteral("UsePlatformComm"), BvKeyRule::Optional, &cr.comm.bUsePlatformComm, pErr)) return false;   // 20261005 ZJH 用工位倍率
        if (!inOpt.readInt(QStringLiteral("CommDelay"), BvKeyRule::Optional, 0, kMaxDelayMs, &cr.nDelayMs, pErr)) return false;       // 20261005 ZJH 工位发送延时
        if (!inOpt.readInt(QStringLiteral("CommXUnitExp"), BvKeyRule::Optional, -kAlignMaxUnitExp, kAlignMaxUnitExp, &cr.comm.unitExp.nX, pErr)) return false;   // 20261005 ZJH 工位 X 指数
        if (!inOpt.readInt(QStringLiteral("CommYUnitExp"), BvKeyRule::Optional, -kAlignMaxUnitExp, kAlignMaxUnitExp, &cr.comm.unitExp.nY, pErr)) return false;   // 20261005 ZJH 工位 Y 指数
        if (!inOpt.readInt(QStringLiteral("CommDUnitExp"), BvKeyRule::Optional, -kAlignMaxUnitExp, kAlignMaxUnitExp, &cr.comm.unitExp.nD, pErr)) return false;   // 20261005 ZJH 工位 D 指数
        BvXmlIn::keepRest(&cr.comm.extra, QStringLiteral("CommOptionInfo"), inOpt);  // 20261005 ZJH CommTimeout（原拼写）、重发次数、数据长度类型原样（S-CFG-06：超时固定 30 s）
    }
    // 20261005 ZJH 生效发送延时：UsePlatformComm=0 取系统值，=1 取工位值（VBA:32107-32139）；>0 不支持（R-008：P1-2 未实现发送前 Sleep）
    const int nEffDelay = cr.comm.bUsePlatformComm ? cr.nDelayMs : sys.sys.nCommDelayMs;   // 20261005 ZJH 生效值
    if (nEffDelay > 0) {  // 20261031 ZJH 生效延时大于 0 就判不支持
        // 20261031 ZJH 出处按生效值来自工位还是系统分别取
        flagUnsupported(ctx, cr.comm.bUsePlatformComm ? in.where(QStringLiteral("CommOptionInfo/CommDelay")) : QStringLiteral("Config.xml#Config/CommDelay"),
                        QStringLiteral("CommDelay"),
                        QCoreApplication::translate("BvImport", "生效的发送延时 %1 ms：P1 未实现发送前延时（R-008）").arg(nEffDelay), &lstUnsupported);
    }
    // 20261006 ZJH P2-2c：单字寄存器模式（RegiterType=0）已执行（05 §3.2 地址表、16 位码与结果、32 位数据区），照导为单字、正常装配，不再记「P1 不执行」
    if (cr.comm.bEnableRwObj) {   // 20261005 ZJH 跨工位对象区（FVAL 折弯链路，P5）
        // 20261031 ZJH 报告记一条已保留，说明读写方向与地址
        flagMarked(ctx, in.where(QStringLiteral("CommParamInfo0/EnableRWObj")), QStringLiteral("EnableRWObj"),
                   QCoreApplication::translate("BvImport", "跨工位对象区（RWObj，%1 DM%2）已启用：原样保留，暂不执行（P5 FVAL）")
                           .arg(cr.comm.nRwObjMode == 0 ? QCoreApplication::translate("BvImport", "写") : QCoreApplication::translate("BvImport", "读"))
                           .arg(cr.comm.areas.nRwObjAddr));
    }
    if (cr.comm.bEnableReadCamAxis) {   // 20261005 ZJH 读相机轴（相机随轴，P6）
        // 20261031 ZJH 报告记一条已保留不执行
        flagMarked(ctx, in.where(QStringLiteral("CommParamInfo0/EnableReadCamAxis")), QStringLiteral("EnableReadCamAxis"),
                   QCoreApplication::translate("BvImport", "读相机轴已启用：原样保留，暂不执行（P6）"));
    }
    if (cr.comm.nQrDataAddrNum > 0 || cr.comm.bHighLowerChange) {   // 20261005 ZJH 二维码区（读码，P5）
        // 20261031 ZJH 报告记一条已保留不执行
        flagMarked(ctx, in.where(QStringLiteral("CommParamInfo0/QrDataRegAddrNum")), QStringLiteral("QrDataRegAddrNum"),
                   QCoreApplication::translate("BvImport", "二维码数据区已配置：原样保留，暂不执行（P5 读码）"));
    }
    // 20261005 ZJH 平台选项
    {
        BvXmlIn inOpt = in.sub(QStringLiteral("PlatformOptionInfo"));                // 20261005 ZJH 子段（整节缺失也不报错，07 §5.6）
        if (!readOptions(ctx, inOpt, &ws.options, &cr.comm, &lstUnsupported, pErr)) return false;   // 20261005 ZJH 读
        // 20261006 ZJH P2-3 位置虚拟总开关开着、形态却不是分离 8 位置：不分离时 BV 对位分派没有对应情形、每次对位都失败（02 §2.5.1）；
        // 分离非 8 位时 BV 的位置下标写死 0..7（越界抛异常或结果无意义），Quartz 品种开了位置虚拟时对位回失败——照导、提示。
        // 20261007 ZJH 评审 m5：补一句后果——Quartz 在非 8 位时把位置虚拟两侧都按没开（拍照 / 已拍好 / 闭环 / FAFO 求取按普通口径，标定后不做虚拟拷贝），
        // BV 则会用对象模板拍目标相机、把对象标定盖到目标标定槽
        if (ws.options.bPositionVirtualMode && !ws.bTargetObjectSeparate) {
            // 20261031 ZJH 报告记一条告警，说明不分离时位置虚拟每次对位都失败
            ctx.pReport->add(BvImportItemKind::Warning, inOpt.where(QStringLiteral("EnableTargetAndObjectPositionVirtualMode")),
                             QCoreApplication::translate("BvImport", "位置虚拟总开关开着，但工位不是目标对象分离：BV 对位分派没有对应情形、每次对位都失败（02 §2.5.1），照导"));
        } else if (ws.options.bPositionVirtualMode && ws.nPositionNum != 8) {  // 20261031 ZJH 分离但不是 8 位置
            // 20261031 ZJH 报告记一条告警，说明非 8 位置时位置虚拟按没开处理及与 BV 的差别
            ctx.pReport->add(BvImportItemKind::Warning, inOpt.where(QStringLiteral("EnableTargetAndObjectPositionVirtualMode")),
                             QCoreApplication::translate("BvImport", "位置虚拟总开关开着，但工位是分离 %1 位（只支持分离 8 位）：品种开了位置虚拟时对位回失败；"
                                                                     "Quartz 在这里把位置虚拟两侧都按没开（拍照、已拍好、闭环拍对象、FAFO 求取都按普通口径，标定后不做虚拟位置拷贝），"
                                                                     "BV 则会用对象模板拍目标相机、把对象标定拷到目标标定槽，照导").arg(ws.nPositionNum));
        }
    }
    // 20261005 ZJH 第二通信口：启用即不支持（平台表那一行已记），整段原样
    // 20261005 ZJH 通道草稿（协议号映射；不支持的记进 lstUnsupported）
    *pChannel = makeChannel(ctx, in.where(QStringLiteral("CommParamInfo0")), cr, &lstUnsupported);
    ws.comm = cr.comm;   // 20261005 ZJH 通信形态（通道名在编排层合并后再填）
    // 20261005 ZJH 权限树不导入（QU-09：沿用 Quartz 用户体系）；登记为已读即丢掉
    if (in.find(QStringLiteral("AuthorizeManagement")) != nullptr) {
        // 20261031 ZJH 报告记一条，说明权限树为何没导入
        ctx.pReport->add(BvImportItemKind::Imported, in.where(QStringLiteral("AuthorizeManagement")),
                         QCoreApplication::translate("BvImport", "权限树不导入（QU-09：沿用 Quartz 用户体系）"));
    }
    // 20261005 ZJH 其余各段原样（工位级相机参数 CamParam、第二通信口、日志、可选对位方式、定位工具表、布局、相机平台、贴合轴…）
    ws.extra.insert(QStringLiteral("bvWorkStation"), in.rest());
    if (!row.raw.isEmpty()) {                                                        // 20261005 ZJH 平台表里没用到的键
        ws.extra.insert(QStringLiteral("bvPlatformTable"), row.raw);                 // 20261005 ZJH 原样
    }
    writeUnsupportedCodes(&ws.extra, lstUnsupported);                                // 20261005 ZJH 不支持项标识（引擎装配时据此拒绝）
    *pWs = ws;     // 20261005 ZJH 输出
    return true;   // 20261005 ZJH 成功
}

}  // namespace quartz::align::bvimport
