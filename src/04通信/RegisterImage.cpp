// 20260913 ZJH M4-P3 Task10：从站寄存器映像实现
#include "RegisterImage.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

// 20261031 ZJH 构造：按钳过的字数分配映像，初值全 0
RegisterImage::RegisterImage(int nSize) {
    // 20260913 ZJH 非正尺寸按 1 处理，不信任调用方。上界 65536 是 Modbus 地址空间的天花板
    const int n = nSize <= 0 ? 1 : (nSize > 65536 ? 65536 : nSize);
    m_words.assign(n, 0);  // 20261031 ZJH 分配 n 个字并清零
}

// 20261031 ZJH 读从 nAddr 起 nCount 个字：越界返回假并清空 pOut，读在读锁内完成
bool RegisterImage::read(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    if (!pOut) return false;  // 20261031 ZJH 防御：没有输出位置就不读
    // 20260913 ZJH 先算边界再取锁：越界判断不需要锁，m_words 的大小构造后不再变
    if (nAddr < 0 || nCount <= 0 || nAddr > size() - nCount) {
        if (pErr) {           // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报读越界，带起址、字数与映像大小
            *pErr = QCoreApplication::translate("RegisterImage", "读地址 %1 数量 %2 超出映像大小 %3").arg(nAddr).arg(nCount).arg(size());
        }
        // 20260913 ZJH 失败时**不许留半份数据**：调用方可能只看返回值就用 pOut
        pOut->clear();
        return false;  // 20261031 ZJH 越界，不读
    }
    QReadLocker locker(&m_lock);  // 20261031 ZJH 持读锁，与写互斥，多个读可并发
    *pOut = m_words.mid(nAddr, nCount);  // 20261031 ZJH 取出这一段字
    return true;                  // 20261031 ZJH 读成功
}

// 20261031 ZJH 写从 nAddr 起的 words：越界一个字都不写，整组在一把写锁内写完
bool RegisterImage::write(int nAddr, const QVector<quint16>& words, QString* pErr) {
    const int nCount = static_cast<int>(words.size());  // 20261031 ZJH 要写的字数
    if (nAddr < 0 || nCount <= 0 || nAddr > size() - nCount) {  // 20261031 ZJH 起址为负、空写或尾部越界都拒绝
        if (pErr) {     // 20261031 ZJH 调用方要原因时才写
            // 20261031 ZJH 报写越界，带起址、字数与映像大小
            *pErr = QCoreApplication::translate("RegisterImage", "写地址 %1 数量 %2 超出映像大小 %3").arg(nAddr).arg(nCount).arg(size());
        }
        return false;   // 20260913 ZJH 一个字都不写。绝不「能写多少写多少」
    }
    QWriteLocker locker(&m_lock);  // 20261031 ZJH 持写锁，整组写完前读方拿不到锁
    for (int i = 0; i < nCount; ++i) m_words[nAddr + i] = words[i];  // 20261031 ZJH 逐字写进映像
    return true;                   // 20261031 ZJH 写成功
}

}   // namespace quartz::comm
