// 20261010 ZJH Q1-3 装配工位的标定存取（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.3）
// 20261011 ZJH Q2a-T4 version 2：键「相机/用途」+ 附带信息；version 1 读进旧条目等迁移（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4.1）
#include "AsmCalibStore.h"
#include "AssemblyDef.h"      // 20261011 ZJH migrateLegacy：按拍照位置表换键
#include "AsmVars.h"          // asmWriteJsonAtomic / asmReadJsonObject / asmKeepBadFile（与引擎变量共用的落盘工具）
#include <QCoreApplication>   // QCoreApplication::translate
#include <QFile>              // 20261011 ZJH 落盘 v2 前把 v1 原文件另存一份
#include <QJsonArray>         // 数组字段
#include <QJsonObject>
#include <QMutexLocker>
#include <QSet>               // 20261011 ZJH 迁移：定义里有的位置名
#include <cmath>              // std::isfinite

namespace quartz::assembly {

namespace {

constexpr int kVersion = 2;                                          // 20261011 ZJH 现在写的版本
constexpr int kImgCount = 2 * align::kCalibMovePointCount;           // 20261011 ZJH 走位像点展平后的个数（12 点 × u、v）
constexpr double kImageSideMax = 1000000.0;                          // 20261012 ZJH Q8 图幅一边的上限（像素；再大就是写坏了）

// 20261010 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261010 ZJH 写出原因
    return false;               // 20261010 ZJH 统一返回失败
}

// 20261010 ZJH 数组 → 定长 double；长度不对或有非数返回 false
bool readArray(const QJsonObject& o, const QString& strKey, int nCount, double* pOut) {
    const QJsonValue v = o.value(strKey);   // 20261010 ZJH 原值
    if (!v.isArray()) return false;         // 20261010 ZJH 不是数组
    const QJsonArray arr = v.toArray();     // 20261010 ZJH 数组
    if (arr.size() != nCount) return false;  // 20261010 ZJH 长度不对
    for (int i = 0; i < nCount; ++i) {             // 20261031 ZJH 逐个元素，边界为 nCount
        if (!arr.at(i).isDouble()) return false;   // 20261010 ZJH 有非数
        pOut[i] = arr.at(i).toDouble();            // 20261010 ZJH 写出
    }
    return true;   // 20261010 ZJH 成功
}

// 20261011 ZJH 变长数组 → double 列：元素全是数、长度是 nStride 的倍数，否则返回 false
bool readList(const QJsonObject& o, const QString& strKey, int nStride, QVector<double>* pOut) {
    const QJsonValue v = o.value(strKey);           // 20261011 ZJH 原值
    if (!v.isArray()) return false;                 // 20261011 ZJH 不是数组
    const QJsonArray arr = v.toArray();             // 20261011 ZJH 数组
    if (arr.size() % nStride != 0) return false;    // 20261011 ZJH 不成组（轴位三个一组）
    QVector<double> vec;                            // 20261011 ZJH 结果
    vec.reserve(arr.size());                        // 20261031 ZJH 预留空间
    for (const QJsonValue& e : arr) {      // 20261031 ZJH 逐个元素
        if (!e.isDouble()) return false;   // 20261011 ZJH 有非数
        vec.push_back(e.toDouble());       // 20261031 ZJH 收下
    }
    *pOut = vec;   // 20261011 ZJH 写出
    return true;   // 20261011 ZJH 成功
}

// 20261010 ZJH double 列 → JSON 数组；有非有限数返回 false
bool writeArray(const double* pIn, int nCount, QJsonArray* pOut) {
    QJsonArray arr;   // 20261010 ZJH 结果
    for (int i = 0; i < nCount; ++i) {              // 20261031 ZJH 逐个值，边界为 nCount
        if (!std::isfinite(pIn[i])) return false;   // 20261010 ZJH 非有限
        arr.append(pIn[i]);                         // 20261010 ZJH 收下
    }
    *pOut = arr;   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH 一份标定 → JSON（只存像素 → 平台要用的几项；v1 的全部、v2 的前六项）
bool calibToJson(const align::CalibInfo& c, QJsonObject* pOut) {
    QJsonObject o;    // 20261010 ZJH 结果
    QJsonArray arr;   // 20261010 ZJH 临时数组
    if (!writeArray(c.h.arrH.data(), 9, &arr)) return false;   // 20261010 ZJH H（行主序）
    o.insert(QStringLiteral("h"), arr);                        // 20261031 ZJH 写入单应矩阵
    const double arrB[2] = {c.vBenchPlatform.dX, c.vBenchPlatform.dY};   // 20261010 ZJH B
    if (!writeArray(arrB, 2, &arr)) return false;                        // 20261031 ZJH B 有非有限数
    o.insert(QStringLiteral("B"), arr);                        // 20261031 ZJH 写入平台基准
    const double arrM[2] = {c.vBenchImage.dX, c.vBenchImage.dY};         // 20261010 ZJH m
    if (!writeArray(arrM, 2, &arr)) return false;                        // 20261031 ZJH m 有非有限数
    o.insert(QStringLiteral("m"), arr);                        // 20261031 ZJH 写入图像基准
    const double arrQ[3] = {c.axisBench.dX, c.axisBench.dY, c.axisBench.dD};   // 20261010 ZJH Q
    if (!writeArray(arrQ, 3, &arr)) return false;              // 20261031 ZJH Q 有非有限数
    o.insert(QStringLiteral("Q"), arr);                        // 20261031 ZJH 写入基准轴位
    if (!std::isfinite(c.dImageToPlatformDeg)) return false;   // 20261010 ZJH φ
    o.insert(QStringLiteral("phi"), c.dImageToPlatformDeg);    // 20261031 ZJH 写入图像到平台的转角
    o.insert(QStringLiteral("valid"), c.bValid);               // 20261010 ZJH 有效
    *pOut = o;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261010 ZJH JSON → 一份标定（缺项或类型不对返回 false）
bool calibFromJson(const QJsonObject& o, align::CalibInfo* pOut) {
    align::CalibInfo c;   // 20261010 ZJH 缺省起
    if (!readArray(o, QStringLiteral("h"), 9, c.h.arrH.data())) return false;  // 20261031 ZJH 单应矩阵
    double arrB[2] = {0.0, 0.0};  // 20261031 ZJH 平台基准 B
    double arrM[2] = {0.0, 0.0};  // 20261031 ZJH 图像基准 m
    double arrQ[3] = {0.0, 0.0, 0.0};  // 20261031 ZJH 基准轴位 Q
    // 20261031 ZJH 读 B、m、Q 三个定长数组，任一不对就算坏
    if (!readArray(o, QStringLiteral("B"), 2, arrB) || !readArray(o, QStringLiteral("m"), 2, arrM) || !readArray(o, QStringLiteral("Q"), 3, arrQ)) return false;
    // 20261031 ZJH 转角必须是数、有效标志必须是布尔
    if (!o.value(QStringLiteral("phi")).isDouble() || !o.value(QStringLiteral("valid")).isBool()) return false;
    c.vBenchPlatform = align::Vec2{arrB[0], arrB[1]};  // 20261031 ZJH 平台基准
    c.vBenchImage = align::Vec2{arrM[0], arrM[1]};     // 20261031 ZJH 图像基准
    c.axisBench = align::Axis3{arrQ[0], arrQ[1], arrQ[2]};  // 20261031 ZJH 基准轴位
    c.dImageToPlatformDeg = o.value(QStringLiteral("phi")).toDouble();  // 20261031 ZJH 图像到平台的转角（度）
    c.bValid = o.value(QStringLiteral("valid")).toBool();               // 20261031 ZJH 有效标志
    *pOut = c;     // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 成功
}

// 20261011 ZJH v2 的一份 → JSON：v1 六项 + 走位像点 img（12 点 u、v 展平）+ 求精增量 g + 附带（axes 三个一组 / residual / maxResidual / ts / position）。
// 有非有限数返回 false
bool entryToJson(const align::CalibInfo& c, const AsmCalibExtra& e, QJsonObject* pOut) {
    QJsonObject o;   // 20261011 ZJH 结果
    if (!calibToJson(c, &o)) return false;   // 20261011 ZJH 六项
    QJsonArray arr;   // 20261011 ZJH 临时数组
    double arrImg[kImgCount];   // 20261011 ZJH 走位像点展平
    for (int i = 0; i < align::kCalibMovePointCount; ++i) {  // 20261031 ZJH 逐个走位点
        arrImg[2 * i] = c.arrObjectImg[static_cast<std::size_t>(i)].dX;  // 20261031 ZJH 第 i 点的 u
        arrImg[2 * i + 1] = c.arrObjectImg[static_cast<std::size_t>(i)].dY;  // 20261031 ZJH 第 i 点的 v
    }
    if (!writeArray(arrImg, kImgCount, &arr)) return false;            // 20261031 ZJH 走位像点有非有限数
    o.insert(QStringLiteral("img"), arr);  // 20261031 ZJH 写入走位像点
    const double arrG[2] = {c.vRefineOffset.dX, c.vRefineOffset.dY};   // 20261011 ZJH 求精增量
    if (!writeArray(arrG, 2, &arr)) return false;                      // 20261031 ZJH 求精增量有非有限数
    o.insert(QStringLiteral("g"), arr);    // 20261031 ZJH 写入求精增量
    QVector<double> vecAxes;   // 20261011 ZJH 走位轴位展平
    for (const align::Axis3& a : e.vecAxes) vecAxes << a.dX << a.dY << a.dD;  // 20261031 ZJH 每个轴位拆成 x、y、d 三个数
    // 20261031 ZJH 走位轴位有非有限数
    if (!writeArray(vecAxes.constData(), static_cast<int>(vecAxes.size()), &arr)) return false;
    o.insert(QStringLiteral("axes"), arr);              // 20261031 ZJH 写入走位轴位
    if (!writeArray(e.vecResidual.constData(), static_cast<int>(e.vecResidual.size()), &arr)) return false;   // 20261011 ZJH 逐点残差
    o.insert(QStringLiteral("residual"), arr);          // 20261031 ZJH 写入逐点残差
    if (!std::isfinite(e.dMaxResidual)) return false;   // 20261011 ZJH 最大残差
    o.insert(QStringLiteral("maxResidual"), e.dMaxResidual);        // 20261031 ZJH 写入最大残差
    o.insert(QStringLiteral("ts"), static_cast<double>(e.nTsMs));   // 20261011 ZJH 毫秒时间戳远小于 2^53，double 存得下
    o.insert(QStringLiteral("position"), e.strPosition);            // 20261011 ZJH 来源位置
    // 20261012 ZJH Q8 图幅：知道才写 size: [w, h]（不知道不写键，老标定文件存一次不多一个键）。
    // 20261012 ZJH Q8 评审 A-M2：写、读同一个范围 [1, 1e6]——范围外的不写（读回来当不知道）
    if (e.nImageW >= 1 && e.nImageH >= 1 && e.nImageW <= kImageSideMax && e.nImageH <= kImageSideMax) {
        o.insert(QStringLiteral("size"), QJsonArray{e.nImageW, e.nImageH});  // 20261031 ZJH 写入图幅
    }
    // 20261014 ZJH Q10b-T3 安装方式：只在随动时写（固定不写键，老标定文件存一次逐字节不变）
    if (e.eMount != AsmMount::Fixed) o.insert(QStringLiteral("mount"), asmMountKey(e.eMount));
    if (!e.strFp.isEmpty()) o.insert(QStringLiteral("fp"), e.strFp);   // 20261026 ZJH P2-f2b：标定指纹（空不写：老文件存一次逐字节不变）
    *pOut = o;     // 20261011 ZJH 写出
    return true;   // 20261011 ZJH 成功
}

// 20261011 ZJH JSON → v2 的一份（缺项或类型不对返回 false：v2 只由本程序写，缺项就是坏了）
bool entryFromJson(const QJsonObject& o, align::CalibInfo* pInfo, AsmCalibExtra* pExtra) {
    align::CalibInfo c;   // 20261011 ZJH 标定
    if (!calibFromJson(o, &c)) return false;   // 20261011 ZJH 六项
    double arrImg[kImgCount];   // 20261011 ZJH 走位像点
    if (!readArray(o, QStringLiteral("img"), kImgCount, arrImg)) return false;  // 20261031 ZJH 走位像点缺或不对
    // 20261031 ZJH 两两还原成走位像点
    for (int i = 0; i < align::kCalibMovePointCount; ++i) c.arrObjectImg[static_cast<std::size_t>(i)] = align::Vec2{arrImg[2 * i], arrImg[2 * i + 1]};
    double arrG[2] = {0.0, 0.0};   // 20261011 ZJH 求精增量
    if (!readArray(o, QStringLiteral("g"), 2, arrG)) return false;              // 20261031 ZJH 求精增量缺或不对
    c.vRefineOffset = align::Vec2{arrG[0], arrG[1]};  // 20261031 ZJH 还原求精增量
    AsmCalibExtra e;            // 20261011 ZJH 附带
    QVector<double> vecAxes;    // 20261011 ZJH 走位轴位（三个一组）
    if (!readList(o, QStringLiteral("axes"), 3, &vecAxes)) return false;  // 20261031 ZJH 轴位缺或不成组
    // 20261031 ZJH 三个一组还原成走位轴位
    for (int i = 0; i + 2 < vecAxes.size(); i += 3) e.vecAxes.push_back(align::Axis3{vecAxes[i], vecAxes[i + 1], vecAxes[i + 2]});
    if (!readList(o, QStringLiteral("residual"), 1, &e.vecResidual)) return false;  // 20261031 ZJH 逐点残差缺或不对
    // 20261031 ZJH 最大残差、时刻、来源位置的类型必须对
    if (!o.value(QStringLiteral("maxResidual")).isDouble() || !o.value(QStringLiteral("ts")).isDouble() || !o.value(QStringLiteral("position")).isString()) return false;
    e.dMaxResidual = o.value(QStringLiteral("maxResidual")).toDouble();   // 20261031 ZJH 最大残差
    // 20261029 ZJH 审核 A3-7：时刻先判 0–2^53 的整数再转（同 AsmVars 的 msOf；原来直接 static_cast，手改成 1e30 是未定义行为）——越界按文件坏了
    const double dTs = o.value(QStringLiteral("ts")).toDouble();          // 20261029 ZJH 原值
    if (!(dTs >= 0.0 && dTs <= 9007199254740992.0) || dTs != std::floor(dTs)) return false;   // 20261029 ZJH 不是范围内的整数：坏
    e.nTsMs = static_cast<qint64>(dTs);                                    // 20261029 ZJH 范围内：精确
    e.strPosition = o.value(QStringLiteral("position")).toString();        // 20261031 ZJH 来源位置
    // 20261012 ZJH Q8 图幅（可选键）：两个 [1, 1e6] 里的整数才收。
    // 20261012 ZJH Q8 评审 A-M2：写坏了只当「不知道」（0）——图幅只管画视野框，不能连坐整份标定（同 EWMA 段读坏只丢那一段）
    if (o.contains(QStringLiteral("size"))) {
        double arrSize[2] = {0.0, 0.0};   // 20261012 ZJH 宽、高
        bool bGood = readArray(o, QStringLiteral("size"), 2, arrSize);   // 20261012 ZJH 是两个数
        for (double d : arrSize) {        // 20261031 ZJH 两个数逐个核
            bGood = bGood && d >= 1.0 && d <= kImageSideMax && d == std::floor(d);   // 20261012 ZJH 在范围里且是整数
        }
        if (bGood) {                      // 20261031 ZJH 图幅可用才收
            e.nImageW = static_cast<int>(arrSize[0]);  // 20261031 ZJH 图宽
            e.nImageH = static_cast<int>(arrSize[1]);  // 20261031 ZJH 图高
        }
    }
    // 20261014 ZJH Q10b-T3 安装方式（可选键，缺 = 固定）：不是字符串或写法认不得按坏——读成固定会拿随动的标定按固定换算
    if (o.contains(QStringLiteral("mount"))) {
        const QJsonValue v = o.value(QStringLiteral("mount"));   // 20261014 ZJH 写法
        if (!v.isString() || !asmMountFromKey(v.toString(), &e.eMount)) return false;  // 20261031 ZJH 不是字符串或认不得
    }
    if (o.contains(QStringLiteral("fp"))) {   // 20261026 ZJH P2-f2b：标定指纹（可选；不是文字按坏文件）
        if (!o.value(QStringLiteral("fp")).isString()) return false;                   // 20261031 ZJH 不是文字按坏文件
        e.strFp = o.value(QStringLiteral("fp")).toString();  // 20261031 ZJH 标定指纹
    }
    *pInfo = c;     // 20261011 ZJH 写出
    *pExtra = e;    // 20261031 ZJH 附带信息写出
    return true;    // 20261011 ZJH 成功
}

// 20261011 ZJH 键的写法对不对：「相机/object」或「相机/target」，相机名非空（相机名里带「/」也认：用途取最后一段）
bool keyLooksRight(const QString& strKey) {
    const qsizetype nSlash = strKey.lastIndexOf(QLatin1Char('/'));   // 20261011 ZJH 最后一个分隔
    if (nSlash <= 0) return false;                             // 20261011 ZJH 没有分隔或相机名为空
    const QString strRole = strKey.mid(nSlash + 1);            // 20261011 ZJH 用途段
    return strRole == QStringLiteral("object") || strRole == QStringLiteral("target");  // 20261031 ZJH 用途必须是 object 或 target
}

// 20261011 ZJH 两份标定的六项逐位相同（迁移时判「同一键两份是不是一样」；v1 只有这六项）
bool sameCore(const align::CalibInfo& a, const align::CalibInfo& b) {
    // 20261031 ZJH 六项逐位比较，不加容差
    return a.h.arrH == b.h.arrH && a.vBenchPlatform.dX == b.vBenchPlatform.dX && a.vBenchPlatform.dY == b.vBenchPlatform.dY
        && a.vBenchImage.dX == b.vBenchImage.dX && a.vBenchImage.dY == b.vBenchImage.dY && a.axisBench.dX == b.axisBench.dX
        && a.axisBench.dY == b.axisBench.dY && a.axisBench.dD == b.axisBench.dD && a.dImageToPlatformDeg == b.dImageToPlatformDeg && a.bValid == b.bValid;
}

// 20261010 ZJH 读坏的告警文字
QString badText(const QString& strFile, const QString& strWhy) {
    // 20261031 ZJH 拼出告警：文件名与原因
    return QCoreApplication::translate("AsmCalibStore", "标定文件「%1」读不进来（%2），按没有标定起，原文件另存为 .bad").arg(strFile, strWhy);
}

}   // namespace

// 20261031 ZJH 记下标定文件路径，读写都用它
AsmCalibStore::AsmCalibStore(const QString& strFile) : m_strFile(strFile) {}

// 20261031 ZJH 从盘上读标定库：读坏了按空起并另存 .bad，告警写进 pWarn，总返回真
bool AsmCalibStore::load(QString* pWarn) {
    QMap<QString, Entry> map;         // 20261011 ZJH 读到的 v2 各份
    QMap<QString, Entry> mapLegacy;   // 20261011 ZJH 读到的 v1 旧条目（位置名 → 一份）
    bool bV1 = false;                 // 20261011 ZJH 盘上是 v1
    QString strWarn;                  // 20261010 ZJH 告警
    QJsonObject o;                    // 20261010 ZJH 文件内容
    bool bMissing = false;            // 20261010 ZJH 不存在
    QString strErr;                   // 20261010 ZJH 原因
    if (asmReadJsonObject(m_strFile, &o, &bMissing, &strErr)) {       // 20261031 ZJH 读到合法 JSON 对象
        const QJsonValue vVer = o.value(QStringLiteral("version"));   // 20261011 ZJH 版本
        const int nVer = vVer.isDouble() ? vVer.toInt() : 0;          // 20261011 ZJH 不是数当 0（认不得）
        // 20261010 ZJH 一份读不进来就整份文件当坏：半套标定比没有标定更危险（对位会在错的坐标系里算）
        if (nVer == 1) {
            // 20261011 ZJH Q1 的格式：按位置名，进旧条目等 migrateLegacy
            const QJsonObject oPos = o.value(QStringLiteral("positions")).toObject();   // 20261010 ZJH 各位置
            for (auto it = oPos.constBegin(); it != oPos.constEnd(); ++it) {            // 20261031 ZJH 逐个位置
                Entry e;   // 20261010 ZJH 这一份
                if (!it.value().isObject() || !calibFromJson(it.value().toObject(), &e.info)) {  // 20261031 ZJH 不是对象或字段不对
                    strErr = QCoreApplication::translate("AsmCalibStore", "位置「%1」的标定字段不全或类型不对").arg(it.key());  // 20261031 ZJH 记下原因
                    break;
                }
                mapLegacy.insert(it.key(), e);   // 20261010 ZJH 收下
            }
            bV1 = true;  // 20261031 ZJH 盘上是 v1
        } else if (nVer == kVersion) {           // 20261031 ZJH 现在的格式
            // 20261011 ZJH 现在的格式：按「相机/用途」
            const QJsonObject oCalibs = o.value(QStringLiteral("calibs")).toObject();   // 20261011 ZJH 各份
            for (auto it = oCalibs.constBegin(); it != oCalibs.constEnd(); ++it) {      // 20261031 ZJH 逐份读
                Entry e;   // 20261011 ZJH 这一份
                if (!keyLooksRight(it.key())) {  // 20261031 ZJH 键的写法不对
                    strErr = QCoreApplication::translate("AsmCalibStore", "键「%1」不是「相机/用途」的写法").arg(it.key());  // 20261031 ZJH 记下原因
                    break;
                }
                if (!it.value().isObject() || !entryFromJson(it.value().toObject(), &e.info, &e.extra)) {      // 20261031 ZJH 不是对象或字段不对
                    strErr = QCoreApplication::translate("AsmCalibStore", "「%1」的标定字段不全或类型不对").arg(it.key());   // 20261031 ZJH 记下原因
                    break;
                }
                map.insert(it.key(), e);   // 20261011 ZJH 收下
            }
        } else {  // 20261031 ZJH 其余版本
            // 20261011 ZJH 认不得的版本（比本程序新，或者根本没写）：按坏文件处理，另存的 .bad 里原样留着
            strErr = QCoreApplication::translate("AsmCalibStore", "版本 %1 认不得").arg(vVer.toVariant().toString());
        }
        if (!strErr.isEmpty()) {  // 20261031 ZJH 中途出过错
            map.clear();         // 20261011 ZJH 整份按空
            mapLegacy.clear();   // 20261031 ZJH 旧条目也清空
            bV1 = false;         // 20261031 ZJH 不再当 v1
            strWarn = badText(m_strFile, strErr);  // 20261031 ZJH 记告警
            asmKeepBadFile(m_strFile);   // 20261010 ZJH 留证据
        }
    } else if (!bMissing) {          // 20261031 ZJH 文件在却读不进来
        strWarn = badText(m_strFile, strErr);  // 20261031 ZJH 记告警
        asmKeepBadFile(m_strFile);   // 20261010 ZJH 留证据
    }
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        m_map = map;                   // 20261010 ZJH 换上
        m_mapLegacy = mapLegacy;       // 20261031 ZJH 换上旧条目
        m_bFileIsV1 = bV1;             // 20261031 ZJH 记下盘上版本
    }
    if (pWarn) *pWarn = strWarn;   // 20261010 ZJH 交回告警
    return true;                   // 20261010 ZJH 工位照常能用（没标定的位置在计算时报「没有标定」）
}

// 20261031 ZJH 把标定库原子写回盘上，盘上还是 v1 时先另存一份 .v1
bool AsmCalibStore::save(QString* pErr) {
    QMap<QString, Entry> map;   // 20261010 ZJH 锁里拷一份
    bool bV1 = false;           // 20261011 ZJH 盘上还是 v1
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 只在拷数据这一小段持锁，转 JSON 与落盘都在锁外
        map = m_map;                  // 20261031 ZJH 拷出各份
        bV1 = m_bFileIsV1;            // 20261031 ZJH 拷出版本标志
    }
    QJsonObject oCalibs;   // 20261011 ZJH 各份
    for (auto it = map.cbegin(); it != map.cend(); ++it) {  // 20261031 ZJH 逐份转 JSON
        QJsonObject oc;   // 20261010 ZJH 这一份
        if (!entryToJson(it.value().info, it.value().extra, &oc)) {  // 20261031 ZJH 有非有限数
            return fail(pErr, QCoreApplication::translate("AsmCalibStore", "「%1」的标定有非有限数，拒绝落盘").arg(it.key()));  // 20261031 ZJH 报出是哪一份
        }
        oCalibs.insert(it.key(), oc);   // 20261010 ZJH 收下
    }
    QJsonObject o;   // 20261010 ZJH 文件
    o.insert(QStringLiteral("version"), kVersion);  // 20261031 ZJH 版本号
    o.insert(QStringLiteral("calibs"), oCalibs);    // 20261031 ZJH 各份标定
    // 20261011 ZJH 盘上还是 Q1 的 v1：覆盖前另存一份 .v1（迁移丢掉的位置、退回旧版程序都还有原件）
    if (bV1) {
        const QString strV1 = m_strFile + QStringLiteral(".v1");   // 20261011 ZJH 另存路径
        QFile::remove(strV1);                                      // 20261011 ZJH 旧的另存先删（copy 不覆盖）
        if (!QFile::copy(m_strFile, strV1)) {                      // 20261031 ZJH 另存失败
            return fail(pErr, QCoreApplication::translate("AsmCalibStore", "旧标定另存为「%1」失败，没有覆盖原文件").arg(strV1));  // 20261031 ZJH 报出另存路径，不覆盖
        }
    }
    if (!asmWriteJsonAtomic(m_strFile, o, pErr)) return false;   // 20261010 ZJH 临时文件 + 改名
    if (bV1) {  // 20261031 ZJH 刚把 v1 升成 v2
        QMutexLocker lock(&m_mutex);   // 20261011 ZJH 盘上已是 v2：以后不再另存
        m_bFileIsV1 = false;           // 20261031 ZJH 清掉「盘上是 v1」的标志
    }
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 拼出标定库的键「相机/用途」
QString AsmCalibStore::keyOf(const QString& strCamera, AsmRole eRole) {
    // 20261011 ZJH 用途写法与装配定义的 role 一致（object / target）
    // 20261012 ZJH Q9b-T2：标定点不单独存（不引入 calib 键：老版本读到不认识的键会把整份判坏）——调用方先经 asmCalibRoleOf
    // 换成这台相机的生产用途；万一直接传了标定点，按目标那份（与「只拍目标的相机标定点标的存目标」一致）。
    // 20261013 ZJH Q9c-T2 料同理按目标那份（裁定 Q9c-R19：不引入 part 键）
    // 20261026 ZJH P2-g1：目标+对象按对象那份（它拍的就是对象 Mark；不引入新键）
    return strCamera + QLatin1Char('/') + (asmObjectSide(eRole) ? QStringLiteral("object") : QStringLiteral("target"));
}

// 20261031 ZJH 取某相机某用途的标定：安装方式或指纹对不上都按没标
bool AsmCalibStore::calibFor(const QString& strCamera, AsmRole eRole, align::CalibInfo* pOut, AsmMount eMount) const {
    QMutexLocker lock(&m_mutex);                                    // 20261011 ZJH 锁
    const auto it = m_map.constFind(keyOf(strCamera, eRole));       // 20261011 ZJH 找
    if (it == m_map.cend()) return false;                           // 20261011 ZJH 没有
    if (it.value().extra.eMount != eMount) return false;            // 20261014 ZJH Q10b-T3 安装方式对不上 = 没标（裁定 Q10b-R7）
    // 20261026 ZJH P2-f2b（裁定 P2f2-5）：指纹对不上 = 没标（平台 / 方式改过）；那一份没记指纹（老标定）或此刻不知道这台相机的指纹：不核
    const QString strNow = m_mapFp.value(strCamera);
    if (!it.value().extra.strFp.isEmpty() && !strNow.isEmpty() && it.value().extra.strFp != strNow) return false;  // 20261031 ZJH 记了指纹、此刻也知道指纹、且对不上
    if (pOut) *pOut = it.value().info;                              // 20261011 ZJH 写出
    return true;                                                    // 20261011 ZJH 有
}

// 20261031 ZJH 写入某相机某用途的标定与附带信息，只改内存
void AsmCalibStore::setCalibFor(const QString& strCamera, AsmRole eRole, const align::CalibInfo& info, const AsmCalibExtra& extra) {
    QMutexLocker lock(&m_mutex);                                    // 20261011 ZJH 锁
    m_map.insert(keyOf(strCamera, eRole), Entry{info, extra});      // 20261011 ZJH 写入（同键覆盖）
}

// 20261031 ZJH 取某相机某用途的附带信息
bool AsmCalibStore::extraFor(const QString& strCamera, AsmRole eRole, AsmCalibExtra* pOut) const {
    QMutexLocker lock(&m_mutex);                                    // 20261011 ZJH 锁
    const auto it = m_map.constFind(keyOf(strCamera, eRole));       // 20261011 ZJH 找
    if (it == m_map.cend()) return false;                           // 20261011 ZJH 没有这一份
    if (pOut) *pOut = it.value().extra;                             // 20261011 ZJH 写出（可能是空的：没给附带）
    return true;                                                    // 20261011 ZJH 有
}

// 20261031 ZJH 换上各相机此刻的标定指纹
void AsmCalibStore::setFingerprints(const QHash<QString, QString>& mapCameraFp) {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 锁
    m_mapFp = mapCameraFp;         // 20261026 ZJH 换上
}

// 20261031 ZJH 内存里全部标定的键
QStringList AsmCalibStore::keys() const {
    QMutexLocker lock(&m_mutex);   // 20261011 ZJH 锁
    return m_map.keys();           // 20261011 ZJH QMap 的键天然升序
}

// 20261031 ZJH 把 v1 旧条目按拍照位置表迁成新键，返回迁出的键数，告警追加到 pWarnings
int AsmCalibStore::migrateLegacy(const AssemblyDef& def, QStringList* pWarnings) {
    QStringList lstWarn;   // 20261011 ZJH 告警
    int nMigrated = 0;     // 20261011 ZJH 迁出几个键
    {
        QMutexLocker lock(&m_mutex);   // 20261011 ZJH 锁
        QMap<QString, QString> mapFrom;   // 20261011 ZJH 键 → 哪个位置给的（判冲突、点名用）
        QSet<QString> setKnown;           // 20261011 ZJH 定义里有的位置名
        // 20261011 ZJH 按位置表顺序走：同一键有几份时「第一份」就是表里靠前的位置，结果不随文件里键的顺序变
        for (const AsmPosition& p : def.vecPositions) {
            if (p.eRole == AsmRole::Calib) continue;   // 20261012 ZJH Q9b-T2 标定点不单独存标定（v1 里不会有它；同名旧条目照「不在表里」告警）
            setKnown.insert(p.strName);                // 20261031 ZJH 登记定义里有的位置名
            const auto it = m_mapLegacy.constFind(p.strName);   // 20261011 ZJH 这个位置的旧条目
            if (it == m_mapLegacy.cend()) continue;             // 20261011 ZJH 旧文件里没有它
            const QString strKey = keyOf(p.strCamera, p.eRole);  // 20261011 ZJH 新键
            if (mapFrom.contains(strKey)) {                     // 20261031 ZJH 这个新键已被前面的位置占了
                // 20261011 ZJH 同一键已由前面的位置给过：一样就算了，不一样告警（留前面那份）
                if (!sameCore(m_map.value(strKey).info, it.value().info)) {
                    // 20261031 ZJH 记告警：两个位置名与键
                    lstWarn << QCoreApplication::translate("AsmCalibStore", "位置「%1」与「%2」同属「%3」，旧标定却不一样：用位置表里靠前的「%2」那份")
                                   .arg(p.strName, mapFrom.value(strKey), strKey);
                }
                continue;
            }
            if (m_map.contains(strKey)) continue;   // 20261011 ZJH 新键已有（新标定）：旧的不覆盖新的
            Entry e = it.value();                   // 20261011 ZJH 这一份
            e.extra.strPosition = p.strName;        // 20261011 ZJH 记下来源位置
            m_map.insert(strKey, e);                // 20261031 ZJH 收下
            mapFrom.insert(strKey, p.strName);      // 20261031 ZJH 记下是哪个位置给的
            ++nMigrated;  // 20261031 ZJH 迁出数加一
        }
        // 20261011 ZJH 定义里没有的位置：丢掉并点名（v1 原文件在第一次落盘时另存为 .v1）
        for (auto it = m_mapLegacy.cbegin(); it != m_mapLegacy.cend(); ++it) {
            if (!setKnown.contains(it.key())) {  // 20261031 ZJH 定义里没有这个位置
                lstWarn << QCoreApplication::translate("AsmCalibStore", "旧标定里的位置「%1」不在拍照位置表里，没有迁（原文件落盘时另存为 .v1）").arg(it.key());  // 20261031 ZJH 记告警
            }
        }
        m_mapLegacy.clear();   // 20261011 ZJH 迁完清空
    }
    if (pWarnings) *pWarnings << lstWarn;   // 20261011 ZJH 追加告警
    return nMigrated;                       // 20261011 ZJH 迁出几个键
}

// 20261031 ZJH 还没迁的 v1 旧条目数
int AsmCalibStore::legacyCount() const {
    QMutexLocker lock(&m_mutex);          // 20261011 ZJH 锁
    return static_cast<int>(m_mapLegacy.size());   // 20261011 ZJH 还没迁的旧条目数
}

}   // namespace quartz::assembly
