#include "LinkBridge.h"

#include <QMetaObject>

namespace quartz::ui {

// 20261031 ZJH 构造：注册排队信号要带的两个主从类型
LinkBridge::LinkBridge(QObject* pParent) : QObject(pParent) {
    // 20260914 ZJH 元类型注册放在构造函数里而不是指望别处调一次：这两个类型只有本类的信号在用，
    // 谁都可能忘了注册，而**忘了的后果是运行期静默失效**——Qt 只在控制台吐一句
    // "Cannot queue arguments of type"，界面上表现为"主从状态永远不更新"。
    // qRegisterMetaType 是幂等的，构造几次都无妨
    qRegisterMetaType<link::SessionState>("quartz::link::SessionState");
    qRegisterMetaType<link::PartVerdict>("quartz::link::PartVerdict");  // 20261031 ZJH 全线判定，「verdictReady」信号要带
}

// 20261031 ZJH 链路状态变了：链路线程上调，按值投递到主线程再发「linkStateChanged」
void LinkBridge::postLinkState(const QString& strLink, link::SessionState state) {
    // 20260914 ZJH 在链路线程上被调。只做值拷贝 + 投递——**不在这里格式化文案**（那是 LinkStatusText
    // 那一层的事，在主线程做）。架构线文档的约定：回调里别做耗时的事，它堵住了心跳就跟着晚。
    // 全部参数按值捕获；this 显式列出（C++20 起隐式捕获 this 已弃用，MSVC /W4 会警告，撞本项目零警告线）
    QMetaObject::invokeMethod(
        this,
        [this, strLink, state] { emit linkStateChanged(strLink, state); },
        Qt::QueuedConnection);
}

// 20261031 ZJH 件号错位或复位恢复：链路线程上调，按值投递到主线程再发「partAlignChanged」
void LinkBridge::postPartAlign(const QString& strStation, bool bAligned, const QString& strWhy) {
    QMetaObject::invokeMethod(  // 20261031 ZJH 转投主线程，全部参数按值捕获
        this,
        [this, strStation, bAligned, strWhy] { emit partAlignChanged(strStation, bAligned, strWhy); },
        Qt::QueuedConnection);
}

// 20261018 ZJH Q13f-T5：那头从机的产线状态（链路线程上调；只做值拷贝 + 投递）
void LinkBridge::postSlaveLine(const QString& strLink, bool bKnown, int nBits, const QString& strError) {
    QMetaObject::invokeMethod(  // 20261019 ZJH 转投主线程（调用方在链路线程或停链路的那条线程上）
        this,  // 20261019 ZJH 上下文是桥本身：桥先没了，排着的调用 Qt 自己丢掉
        [this, strLink, bKnown, nBits, strError] { emit slaveLineChanged(strLink, bKnown, nBits, strError); },   // 20261018 ZJH 全部按值捕获
        Qt::QueuedConnection);  // 20261019 ZJH 排队（不在调用方线程上发信号）
}

// 20261031 ZJH 全线判定出来了：汇总线程上调，按值投递到主线程再发「verdictReady」
void LinkBridge::postVerdict(const link::PartVerdict& verdict) {
    // 20260914 ZJH 在**汇总线程**上被调（架构线文档点名的唯一例外）。PartVerdict 里有两个 QStringList
    // （lstMissing / lstNotOk），按值捕获即深拷贝——Qt 容器是隐式共享的，拷贝本身很便宜，
    // 而真正要紧的是**不能捕获引用**：投递之后架构线那份可能已经被下一件覆盖了
    QMetaObject::invokeMethod(
        this,
        [this, verdict] { emit verdictReady(verdict); },
        Qt::QueuedConnection);
}

}
