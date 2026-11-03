#pragma once
// ============================================================================
// 20261012 ZJH Q9a 机械手通用 TCP 文本协议：设置与编解码（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4、
// 裁定 Q9a-R3 模板化、R4 运动拆开且不重发）。纯函数，只用 Qt Core（不含 04）。
//
// 缺省口径（现场机器人程序照它写一个 socket 循环就能接；品牌原生协议另写驱动，D12）：
//   视觉 → 机械手：MOVE x,y,z,rx,ry,rz          机械手 → 视觉：OK（接了）| ERR 原因（拒了）；到位后再来一行 DONE
//   视觉 → 机械手：GETPOS                        机械手 → 视觉：POS x,y,z,rx,ry,rz
// 关键字按行首匹配、不分大小写、后面要么结束要么不是字母数字（OK 不会认成 OKAY）；数按小数位定点写，负号照写，−0 写成 0。
// ============================================================================
#include "AlignStage.h"   // align::AxisVec：实轴 X / Y / Rz
#include <QByteArray>
#include <QString>

namespace quartz::assembly {

// 20261012 ZJH 机械手运动输出的协议（全部可改；方案 motion.robot 段）
struct AsmRobotMotionDef {
    QString strMove = QStringLiteral("MOVE {x},{y},{z},{rx},{ry},{rz}");   // 20261012 ZJH 下发模板：占位 {x} {y} {z} {rx} {ry} {rz}，{x} {y} {rz} 必须有
    // 20261012 ZJH Q9b-T6 也认增量 {dx} {dy} {drz}（相对下发前读回的当前位姿；每根轴绝对或增量二选一）
    QString strAck = QStringLiteral("OK");          // 20261012 ZJH 应答：接了（行首）
    QString strError = QStringLiteral("ERR");       // 20261012 ZJH 应答 / 主动来的行：拒了或出错（行首，后面是原因）
    QString strDone = QStringLiteral("DONE");       // 20261012 ZJH 到位：对端主动来的一行（行首；等 DONE 时用）
    QString strGetPos = QStringLiteral("GETPOS");   // 20261012 ZJH 读当前位姿的命令（原样发）
    QString strPos = QStringLiteral("POS");         // 20261012 ZJH 位姿应答的开头（行首）
    QString strPosFields = QStringLiteral("x,y,z,rx,ry,rz");   // 20261012 ZJH POS 后面各数的含义与顺序（x / y / z / rx / ry / rz / _ = 不要）；x、y、rz 必须有
    bool    bWaitDone = true;      // 20261012 ZJH 真 = 等 DONE；假 = 轮询 GETPOS 到位
    double  dZ = 0.0;              // 20261012 ZJH 恒定 Z（mm，平面作业）
    double  dRx = 180.0;           // 20261012 ZJH 恒定 Rx（度）
    double  dRy = 0.0;             // 20261012 ZJH 恒定 Ry（度）
    int     nDecimals = 3;         // 20261012 ZJH 数的小数位（0–6）
    double  dInPosMm = 0.01;       // 20261012 ZJH 轮询到位门限（mm，(0, 10]）
    double  dInPosDeg = 0.01;      // 20261012 ZJH 轮询到位门限（度，(0, 10]）
    int     nAckTimeoutMs = 1000;  // 20261012 ZJH 等应答的时限（50–2000 ms：通道单次请求的上限是 2 s）
    int     nPollMs = 50;          // 20261012 ZJH 轮询到位的周期（10–1000 ms）

    bool operator==(const AsmRobotMotionDef&) const = default;   // 20261012 ZJH 逐字段相等（向导「没变不重装」）
    // 20261012 ZJH 校验：模板占位认得且 x / y / rz 齐、关键字非空、POS 字段认得且 x / y / rz 各一个、数在范围里。不过返回 false 并点名
    bool validate(QString* pErr) const;
};

// 20261012 ZJH Q9a-T4 机器人请求的设置（方案 robotReq 段，只在开着时写；设计 §1.6）：
//   机械手 → 视觉：REQ <动作> [品种] [件号]        动作 = 命令号 1–8（同 PLC 命令字）或名字 TARGET / OBJECT / COMPUTE / RECHECK / FULL / CALIB /
//                                                   PICKTEACH（TEACH）/ PICK；20261013 ZJH Q9c 评审 A-I2：GRIP（或 9）= 记抓取位；
//                                                   品种 1 起（0 = 不换；20261102 ZJH 第 2 刀 D3：只认不换，2 起回错误码 3），件号无符号整数
//   视觉 → 机械手：OK <动作> x,y,rz,dx,dy,dd,loops（成功：实轴目标 = 控制器坐标、偏差 / 残差、闭环次数）
//                 NG <动作> <错误码>（判 NG / 出错 / 忙 / 被中止；错误码同 PLC 的错误码表）
struct AsmRobotReqDef {
    bool    bEnabled = false;                         // 20261012 ZJH 开着没有
    QString strChannel;                               // 20261012 ZJH 文本通道（不许与机械手运动输出同一条，裁定 Q9a-R5）
    QString strRequest = QStringLiteral("REQ");       // 20261012 ZJH 请求关键字（行首，不分大小写）
    QString strOk = QStringLiteral("OK {cmd} {x},{y},{rz},{dx},{dy},{dd},{loops}");   // 20261012 ZJH 成功回复：占位 {cmd} {x} {y} {rz} {dx} {dy} {dd} {loops} {part}
    QString strNg = QStringLiteral("NG {cmd} {err}");  // 20261012 ZJH 判 NG / 出错回复：占位 {cmd} {err} {part}
    int     nDecimals = 3;                            // 20261012 ZJH 回复里数的小数位（0–6）

    bool operator==(const AsmRobotReqDef&) const = default;   // 20261012 ZJH 逐字段相等（向导「没变不重装」）
    // 20261012 ZJH 校验：关键字不空、两个模板不空且占位认得、小数位 0–6（通道要不要有由定义校验管）。不过返回 false 并点名
    bool validate(QString* pErr) const;
};

// 20261012 ZJH 一行是不是以关键字开头（不分大小写；关键字后面要么结束、要么不是字母数字）。是的话 *pRest = 关键字之后去掉首尾空白与分隔符的部分
bool asmRobotLineIs(const QString& strKeyword, const QByteArray& line, QString* pRest = nullptr);
// 20261012 ZJH 按模板格式化 MOVE：实轴 X / Y / Rz 与恒定 Z / Rx / Ry 填进占位（实轴要 3 根）
// 20261012 ZJH Q9b-T6 pCurrent = 下发前读回的当前位姿（增量占位要它）；模板有增量占位却没给时交回空行（调用方据此不发）
QByteArray asmRobotFormatMove(const AsmRobotMotionDef& def, const align::AxisVec& axes, const align::AxisVec* pCurrent = nullptr);
// 20261012 ZJH Q9b-T6 MOVE 模板里有没有增量占位 {dx} {dy} {drz}（有就要下发前读一次当前位姿）
bool asmRobotMoveNeedsCurrent(const AsmRobotMotionDef& def);
// 20261012 ZJH Q9b-T6 角度差归到 (−180°, 180°]（增量 drz 用）
double asmRobotWrapDeg(double dDeg);
// 20261012 ZJH Q9b-T6 机械手真正收到的目标（核到位用）：绝对占位的轴 = 按小数位取整的目标；增量占位的轴 = 当前 + 按小数位取整的增量。
// pCurrent 空 = 同 asmRobotRoundedAxes
align::AxisVec asmRobotSentAxes(const AsmRobotMotionDef& def, const align::AxisVec& target, const align::AxisVec* pCurrent);
// 20261012 ZJH 解析 POS 行 → 实轴 X / Y / Rz（按 strPosFields 取；开头不对、个数不对、不是有限数都报错并带原文）
bool asmRobotParsePos(const AsmRobotMotionDef& def, const QByteArray& line, align::AxisVec* pAxes, QString* pErr);
// 20261012 ZJH 一个数的写法（按小数位定点，−0 写成 0）
QString asmRobotNumber(double dValue, int nDecimals);
// 20261012 ZJH Q9a 评审 A-I5：机械手真正收到的目标——X / Y / Rz 按小数位取整（与 MOVE 里写的同一个数）。核到位要拿它比，
// 拿没取整的目标比，小数位少时机械手早到了也永远差一截
align::AxisVec asmRobotRoundedAxes(const AsmRobotMotionDef& def, const align::AxisVec& axes);
// 20261012 ZJH Q9a 评审 A-M4：模板 / 关键字里不许有回车、换行、空字符（线路上会变成两行，一问一答从此错位）。有就返回 false
bool asmRobotTextIsOneLine(const QString& str);

}   // namespace quartz::assembly
