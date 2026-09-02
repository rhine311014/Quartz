#pragma once
#include <QString>
#include <QVector>
#include <QtGlobal>
namespace quartz::abi {
// 20260902 ZJH 算子访问通信的只读接口，实现在主程序（CommPool），算子看不见实现类（spec §5.7）。S3 才有实现
class ICommAccess {
public:
    virtual ~ICommAccess() = default;
    virtual bool readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
    virtual bool writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) = 0;
    // 新虚函数只准追加在末尾
};
}
