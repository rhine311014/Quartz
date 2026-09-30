// 20260913 ZJH M4-P3 Task10：从站寄存器映像实现
#include "RegisterImage.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

RegisterImage::RegisterImage(int nSize) {
    // 20260913 ZJH 非正尺寸按 1 处理，不信任调用方。上界 65536 是 Modbus 地址空间的天花板
    const int n = nSize <= 0 ? 1 : (nSize > 65536 ? 65536 : nSize);
    m_words.assign(n, 0);
}

bool RegisterImage::read(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) const {
    if (!pOut) return false;
    // 20260913 ZJH 先算边界再取锁：越界判断不需要锁，m_words 的大小构造后不再变
    if (nAddr < 0 || nCount <= 0 || nAddr > size() - nCount) {
        if (pErr) {
            *pErr = QCoreApplication::translate("RegisterImage", "读地址 %1 数量 %2 超出映像大小 %3").arg(nAddr).arg(nCount).arg(size());
        }
        // 20260913 ZJH 失败时**不许留半份数据**：调用方可能只看返回值就用 pOut
        pOut->clear();
        return false;
    }
    QReadLocker locker(&m_lock);
    *pOut = m_words.mid(nAddr, nCount);
    return true;
}

bool RegisterImage::write(int nAddr, const QVector<quint16>& words, QString* pErr) {
    const int nCount = static_cast<int>(words.size());
    if (nAddr < 0 || nCount <= 0 || nAddr > size() - nCount) {
        if (pErr) {
            *pErr = QCoreApplication::translate("RegisterImage", "写地址 %1 数量 %2 超出映像大小 %3").arg(nAddr).arg(nCount).arg(size());
        }
        return false;   // 20260913 ZJH 一个字都不写。绝不「能写多少写多少」
    }
    QWriteLocker locker(&m_lock);
    for (int i = 0; i < nCount; ++i) m_words[nAddr + i] = words[i];
    return true;
}

}   // namespace quartz::comm
