#pragma once
// 20260914 ZJH 用户 09-14 要求的「预览」态（相机脱离触发自由出图、期间不做检测）用的帧桥：
// 相机线程把帧丢进来，界面线程取走显示。
//
// **只留最新一帧，旧的立即释放**——这是本类唯一要紧的设计决定，理由有两条，都不是性能上的讲究：
// ① 预览回答的问题是"相机**此刻**看到什么"（对焦、对位时用）。排队会让画面比现实慢上几帧，
//    用户拧一下镜头要等一会儿才看到变化，就会拧过头；
// ② `abi::FramePtr` 每持有一份就**钉住一块帧池块**，池是定长的。自由出图时相机按帧率一直产，
//    界面若来不及取就会攒住越来越多的块，最后把池吃光——那时候连退出预览重启产线都拿不到块。
// 于是这里不做队列，只做一个"最新值"的格子：新的覆盖旧的，被覆盖的那一份当场析构、块立刻还给池。
//
// 线程约定：postFrame 在相机线程调（任意线程都行），takeLatest 只在界面线程调。两者之间靠互斥量，
// 信号 framePosted 走队列连接把"有新帧了"这件事投递到界面线程——**信号不带帧**，带了就等于又排了一次队。
#include "Frame.h"

#include <QMutex>
#include <QObject>

namespace quartz::ui {

// 20261031 ZJH 预览帧桥：只留最新一帧的格子，相机线程写、界面线程取
class PreviewBridge : public QObject {
    Q_OBJECT
public:
    explicit PreviewBridge(QObject* pParent = nullptr) : QObject(pParent) {}  // 20261031 ZJH 构造：只把父对象转给 QObject

    // 20260914 ZJH 相机线程调。覆盖式写入：上一帧若还没被取走就在这里被丢掉（析构 → 帧池块归还）。
    // 每次都发信号而不是"没人取时才发"：Qt 的队列连接自己会合并不了重复事件，但界面那边一次
    // takeLatest 就把格子清空了，多发几次只是多几次空转的槽调用，比漏发一次导致画面卡住便宜得多
    void postFrame(const abi::FramePtr& pFrame);

    // 20260914 ZJH 界面线程调。取走并清空格子；没有新帧时返回空指针（调用方据此不做任何事，
    // 别画一张空的 HImage——那会让 HalconView 每帧抛两次异常并跳过 FlushBuffer，屏幕冻在旧图上）
    abi::FramePtr takeLatest();

    // 20260914 ZJH 退出预览时调，把格子里压着的那一帧丢掉。不清的话它会一直钉着一块帧池块，
    // 而那块正是产线重新启动时要用的
    void clear();

signals:
    // 20260914 ZJH 只说"有新帧了"，**不带帧**——带了就等于绕过上面那个"只留最新"的格子又排了一次队
    void framePosted();

private:
    QMutex        m_mutex;  // 20261031 ZJH 保护最新帧格子的锁，相机线程与界面线程都要拿
    abi::FramePtr m_pLatest;  // 20261031 ZJH 最新一帧的格子，为空表示没有待取的新帧
};

}
