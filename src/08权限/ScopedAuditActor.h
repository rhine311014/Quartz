#pragma once
// 20260925 ZJH P1 复查 R3：**这一段操作在审计里记在谁头上，由做这件事的代码自己说清楚**，不靠信号槽的连接顺序。
//
// 背景：注销时 PermGuard::userChanged 连着三个槽——运行画面「强制退出调机态」（构造时连，最先跑）、
// 组合根的 Audit::setUser + 记「注销」、组合根的降权回滚（20261111 ZJH S5：降权回滚是节点设置窗口的，窗口撤了，这第三个槽已删，守卫照旧给前两件系统代人做的事用）。于是：
//   · 「强制退出调机态」那条记在**刚注销的工程师**头上——他并没有做这件事，这件事就是因为他走了才发生的；
//   · 降权回滚逐键 setParam 的每一条「参数 X 从 a 改成 b」都记在**操作员**头上——
//     而 A2 要堵的正是「操作员能改产线参数」，事后追查会得出恰好相反的结论。
// 这两件事都是系统代人做的。本守卫在作用域内把审计用户换成指定的名字，出作用域换回原来那个。
//
// 局限（有意接受）：Audit 的用户名是进程内唯一的一份。守卫生效的这几毫秒里，
// 若别的线程恰好也在 setParam（远程改参），那一条也会记成这个名字。守卫只包住主线程上一小段同步代码，
// 把它做成逐调用传参要改 Solution::setParam 的签名、波及所有调用方——不值得
#include "Audit.h"

#include <QString>

namespace quartz::ui {

// 20261031 ZJH 作用域守卫：构造时把审计用户换成指定名字，析构时换回原来的
class ScopedAuditActor {
public:
    // 20260925 ZJH strActor —— 本作用域内审计记在谁头上，例如「系统（降权回滚）」
    explicit ScopedAuditActor(const QString& strActor)
        : m_strPrev(foundation::Audit::user()) {   // 记下原来是谁，出作用域换回去
        foundation::Audit::setUser(strActor);      // 20261031 ZJH 本作用域内的审计记在 strActor 头上
    }
    ~ScopedAuditActor() { foundation::Audit::setUser(m_strPrev); }   // 换回原来的用户（哪怕中途别处又改过）

    ScopedAuditActor(const ScopedAuditActor&) = delete;              // 20261031 ZJH 不许拷贝，免得两份守卫各换回一次
    ScopedAuditActor& operator=(const ScopedAuditActor&) = delete;   // 20261031 ZJH 不许赋值，理由同上

private:
    QString m_strPrev;   // 进作用域前的审计用户
};

}
