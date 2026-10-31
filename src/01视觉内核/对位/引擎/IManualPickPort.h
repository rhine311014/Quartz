#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-2b：手动选点端口——定位失败（重拍之后仍失败）且开了手动选点时，引擎经它请界面让操作员在图上点 Mark。
//
// 规格：04 §4.6「重试与手动兜底」、03 §1.5 第 8 步、05 §7.7（手动搜索标志 B+56 / 单字 B+23）、10 章 S-HSK-12、S-RT-02（停止必须能打断手动选点）、
//       QU-10（手动选点加可配超时）、X-66（BV 手动选点同步阻塞工作线程）。
// 源：vsBaseVisionAlign.cpp（下称 B）49243-49303 ExcuteManualSearch：对每个**仍失败**的位置 SendMessage(WM_OBJ_TAR_MANUAL_SELECT_MARK, 类型, 位置)
//     同步等对话框；任一返回 0（取消）整体失败；对话框把点写进结果槽并置 OK。
//
// 为什么做成「发起 → 轮询 → 撤销」而不是一个阻塞调用：
//   · BV 是同步 SendMessage、没有超时：操作员不点，工作线程永远挂着，停止运行也打断不了（只能强杀）。Quartz 的引擎线程自己计时（超时可配，
//     QU-10）、每 ≤20 ms 看一次停止标志（S-RT-02），到点或停止就 cancelPick 让界面收起对话框——端口实现不必自己实现超时与停止；
//   · 界面线程不能被引擎线程同步调用（引擎线程等界面、界面又在等引擎重装时会死锁，04 §7.6）：beginPick 只投递、pollPick 只查状态，都不阻塞。
// 线程：三个方法都在**对位引擎线程**上调用；实现负责把请求投到界面线程、把结果安全地交回来。
// 生命期：端口由组合根持有、长于引擎；没接端口（nullptr）时引擎按「界面不可用」处理——手动选点失败，指令照定位失败回复。
// 界面对话框（在图上点、确认 / 取消、显示超时倒计时）在 P2-5 做；本段用例用替身端口（脚本：点在哪、隔几次查询才点、取消、永不响应）。
// ============================================================================
#include "IPositionPort.h"   // 20261006 ZJH P2-2b 评审 m8 PosAux：选点结果带辅助点
#include <QString>    // 工位名、节点名、失败原因
#include <QtGlobal>   // qint64 / quint64
#include <array>      // 20261006 ZJH 辅助点数组

namespace quartz::align {

// 20261006 ZJH 一次手动选点请求（一个位置一个请求；BV 也是逐个位置弹框）
struct ManualPickRequest {
    quint64 nRequestId = 0;      // 20261006 ZJH 引擎给的请求号（同一引擎内单调递增；poll / cancel 用它对号）
    QString strWorkstation;      // 20261006 ZJH BV 工位名（界面标题用）
    int nMarkType = 0;           // 20261006 ZJH 0 目标 / 1 对象（BV WM_OBJ_TAR_MANUAL_SELECT_MARK 的 wParam；2 折弯检测归 P5）
    int nPosition = -1;          // 20261006 ZJH BV 位置号（0 起）
    QString strStation;          // 20261006 ZJH 这个位置的 Quartz 工位名：界面取它最近一帧当底图（图像引用）
    QString strMarkNode;         // 20261006 ZJH 定位节点名（界面可显示模板 / 框选范围）
    int nProduct = -1;           // 20261006 ZJH 当前品种（0 起）
    qint64 nFrameTsUs = 0;       // 20261006 ZJH 定位失败的那一帧的采集时刻（与 PosResult::nFrameTsUs 同源）：界面据此核对底图是不是这一帧
    int nImageWidth = 0;         // 20261006 ZJH 那一帧的宽（像素）
    int nImageHeight = 0;        // 20261006 ZJH 那一帧的高
    int nTimeoutMs = 0;          // 20261006 ZJH 引擎等多久（界面可显示倒计时；到点引擎会 cancelPick）
};

// 20261006 ZJH 操作员点出来的结果（像素坐标，与定位节点输出同一坐标系：x = 列、y = 行，角度按 BV 正向度）
struct ManualPickResult {
    double dX = 0.0;        // 20261006 ZJH 主点 x
    double dY = 0.0;        // 20261006 ZJH 主点 y
    double dAngleDeg = 0.0;  // 20261006 ZJH 角度（对话框给不出就 0）
    // 20261006 ZJH P2-2b 评审 m8：辅助点 0..3（BV 对话框把整个 CCoordPos 赋进结果槽，含辅助点，B:53729-53730 / 53771-53772）。
    // 对话框给不出就保持全 0——引擎照写进结果槽，失败那一拍残留的辅助点不会被带进重构
    std::array<PosAux, 4> arrAux{};
};

// 20261006 ZJH 一次请求的状态
enum class ManualPickState {
    Pending,     // 20261006 ZJH 还在等操作员
    Picked,      // 20261006 ZJH 点好并确认（*pOut 有效）
    Cancelled    // 20261006 ZJH 操作员取消（BV SendMessage 返回 0：整体失败）
};

class IManualPickPort {
public:
    virtual ~IManualPickPort() = default;   // 20261006 ZJH 经接口指针销毁实现

    // 20261006 ZJH 发起一次请求（不阻塞，只投递）。返回假 = 界面不可用（没有主窗口、正在关闭……），*pErr 写原因（已翻译）
    virtual bool beginPick(const ManualPickRequest& req, QString* pErr) = 0;
    // 20261006 ZJH 查询请求 nRequestId 的状态（不阻塞）；Picked 时写 *pOut。不认识的请求号按 Cancelled
    virtual ManualPickState pollPick(quint64 nRequestId, ManualPickResult* pOut) = 0;
    // 20261006 ZJH 撤销请求（引擎超时 / 停止运行时调；不阻塞）：界面收起对话框，之后这个请求号不再有结果
    virtual void cancelPick(quint64 nRequestId) = 0;
};

}  // namespace quartz::align
