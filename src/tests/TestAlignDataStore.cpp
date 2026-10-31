// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位运行数据（品种表 / 标定 / SearchData）独立文件与 AlignDataStore 的规格用例。
//
// 压舱的五条：
//   ① load(save()) 恒等——同一份数据写出的字节逐字相同、读回的值逐位相同（含未知键、P2 原样字段、评价表里算不出的 NaN）；
//   ② 原子写——写失败时盘上原文件与内存快照都不动，不留临时文件；
//   ③ 失败不留半套——整套写（BV 导入）中途失败，正式目录逐字节不变；死在对换中途，下次 load 恢复成写入前的整套；
//   ④ 坏文件报错不重建（S-CFG-17，X-15 有意偏离 BV 的静默重建）；版本比本程序新的拒读、拒覆盖；
//   ⑤ 线程契约——引擎线程写、界面线程读，读到的快照永不撕裂，发布后盘上与内存一致。
// 一次性临时目录用 QTemporaryDir（用例结束自动删），不碰现场 recipes/。
#include <doctest/doctest.h>
#include "AlignDataStore.h"   // 被测：AlignDataStore 与三类数据模型
#include "BvParamDecode.h"    // 20261006 ZJH kBvMultiTargetMax：多目标槽组数
#include <QDir>               // 目录检查
#include <QDirIterator>       // 递归列文件（查临时文件残留）
#include <QFile>              // 读写原始字节
#include <QJsonArray>         // 构造未知键
#include <QJsonDocument>      // 字节级比对
#include <QTemporaryDir>      // 一次性目录
#include <algorithm>          // std::max：读线程记最大版本
#include <atomic>             // 线程间计数与停止标志
#include <cmath>              // std::isnan：评价表 NaN 往返
#include <limits>             // quiet_NaN
#include <string>             // INFO 打印 QString
#include <thread>             // 并发读写
#include <vector>             // 读线程表
#include <chrono>             // 20261029 ZJH std::chrono::milliseconds：A1-5 独占多久
#ifdef _WIN32
#include <windows.h>          // 20261029 ZJH CreateFileW：A1-5 以「不共享」打开文件，模拟别的程序短暂独占
#endif

using namespace quartz::align;

namespace {

// 20261005 ZJH 读文件全部字节（不存在返回空）
QByteArray fileBytes(const QString& strPath) {
    QFile f(strPath);                               // 20261005 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) {             // 20261005 ZJH 打不开
        return QByteArray();                        // 20261005 ZJH 返回空
    }
    return f.readAll();                             // 20261005 ZJH 返回全部字节
}

// 20261005 ZJH 写原始字节（造坏文件、旧版本文件用）
void writeBytes(const QString& strPath, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261005 ZJH 建父目录
    QFile f(strPath);                                   // 20261005 ZJH 文件
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));   // 20261005 ZJH 必须能写
    f.write(bytes);                                     // 20261005 ZJH 写入
}

// 20261005 ZJH 目录下全部文件（相对路径、排序），查残留用
QStringList listFiles(const QString& strRoot) {
    QStringList lst;                                                                  // 20261005 ZJH 结果
    QDirIterator it(strRoot, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);   // 20261005 ZJH 递归
    while (it.hasNext()) {                                                            // 20261005 ZJH 逐个
        lst << QDir(strRoot).relativeFilePath(it.next());                             // 20261005 ZJH 相对路径
    }
    lst.sort();   // 20261005 ZJH 排序：比对稳定
    return lst;   // 20261005 ZJH 返回
}

// 20261005 ZJH 对象 → 紧凑字节
QByteArray bytesOf(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);   // 20261005 ZJH 返回
}

// 20261005 ZJH 一个「各字段都不是缺省值」的品种：用难对付的浮点（0.1+0.2、1e-7、长小数）测全精度往返
AlignProduct richProduct(int nSeed) {
    AlignProduct p = AlignProduct::makeDefault(2);                       // 20261005 ZJH 2 个位置
    p.strName = QStringLiteral("品种-%1").arg(nSeed);                    // 20261005 ZJH 中文名
    p.precision = AlignPrecision{0.1 + 0.2, 1e-7, 0.123456789012345, 10, PrecisionType::Platform};   // 20261005 ZJH 精度与次数
    p.nTargetSearchDelayMs = 100;                                        // 20261005 ZJH 延时
    p.nObjectSearchDelayMs = 200;
    p.nObjectSearchDelay2Ms = 200;
    p.bObjectSearchDelay2Enable = true;
    p.offsetFlags.bReverseY = true;                                      // 20261005 ZJH 补偿方向
    p.offsetFlags.bSwapXY = true;
    p.eOffsetCoord = OffsetCoordType::PlatformCoord;
    p.baseOffset = OffsetEntry{0.1, 0.2, 0.3};                           // 20261005 ZJH R-26 的基础补偿
    for (int i = 0; i < kOffsetGroupCount; ++i) {                        // 20261005 ZJH 25 组补偿各不相同
        p.arrOffset[static_cast<std::size_t>(i)] = OffsetEntry{i * 0.001 + nSeed, -i * 0.0007, i * 1e-9};
        p.arrBenchOffset[static_cast<std::size_t>(i)] = OffsetEntry{-1.0 * i, 2.0 * i, 0.5};
        p.arrTargetFixOffset[static_cast<std::size_t>(i)] = OffsetEntry{3.0, -3.0, i * 0.25};
    }
    p.arrOffsetTip[2] = QStringLiteral("左偏");                         // 20261005 ZJH 补偿备注
    p.bTargetOffsetEnable = true;
    p.vTargetOffset = Vec2{0.05, -0.05};
    p.outputReverse.bReverseD = true;
    p.solve.e2v2 = Align2v2Mode::AuxPosCenter;                           // 20261005 ZJH 求解方式 7
    p.solve.dWeight = 0.35;
    p.solve.eVertical = VerticalMode::Plus90;
    p.vecChecks[0].nCheckMode = 1;                                       // 20261005 ZJH 检查模式
    p.vecChecks[0].dTargetDisThreshold = 200.0;                          // 20261005 ZJH 现场阈值 200（07 §10.2）
    p.vecChecks[0].arrNewTargetDis[3] = 12.3456;
    p.vecChecks[0].extra.insert(QStringLiteral("futureCheck"), true);    // 20261005 ZJH 检查组未知键
    p.target.bCandidateEnable = true;                                    // 20261005 ZJH 候补
    p.target.arrCandidateValid = {false, true, true, false, false};
    REQUIRE(p.target.vecShutters.size() == 2);                           // 20261005 ZJH 取下标前确认长度
    p.target.vecShutters[1][2].bShutterEnable = true;                    // 20261005 ZJH 模板级曝光
    p.target.vecShutters[1][2].dShutterMs = 12.5;
    AlignProductCamera cam;                                              // 20261005 ZJH 品种级相机
    cam.dShutterMs = 15.0;
    cam.dGain = 1.5;
    cam.optGamma = 0.8;                                                  // 20261005 ZJH 只设了 Gamma：其余可选项「未设」
    cam.optTriggerMode = -1;
    cam.extra.insert(QStringLiteral("DeviceID"), QStringLiteral("MV-CU013-A0UM(DA3245880)"));   // 20261005 ZJH 工位级键原样带着
    p.vecCameras.push_back(cam);
    // 20261005 ZJH P2 才用的 Job.xml 字段：原样留在 extra（导入器放什么这里就保存什么）
    p.extra.insert(QStringLiteral("bvAlignPosSet"), QJsonObject{{QStringLiteral("eObjectAlignPos"), 2}, {QStringLiteral("List_EnableObjectPos"), QJsonArray{1, 1, 0}}});
    p.extra.insert(QStringLiteral("bvWeldInfo"), QJsonObject{{QStringLiteral("AmmendRatioX"), 1.0}});
    return p;   // 20261005 ZJH 返回
}

// 20261005 ZJH 一个标定过的记录（槽 0 有效、带评价，评价里 h0/h4 算不出 = NaN）
AlignCalibRecord richCalib(const AlignStoreShape& shape) {
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(shape);   // 20261005 ZJH 形状正确的缺省
    rec.strName = QStringLiteral("标定方案1");
    REQUIRE(rec.vecPositions.size() == shape.nPositionNum);        // 20261005 ZJH 取下标前确认长度
    REQUIRE(rec.vecSlots.size() == shape.calibSlotCount());
    rec.vecPositions[0].param.poseStep = Pose{5.0, 5.0, 8.0};      // 20261005 ZJH 样例 WS0/001：5 mm / 5 mm / 8°
    rec.vecPositions[0].param.nRefineTimes = 0;                    // 20261005 ZJH 求精 0
    rec.vecPositions[0].param.nSearchDelayMs = 1000;               // 20261005 ZJH 延时 1000 ms
    rec.vecPositions[0].vImageSize = Vec2{1280.0, 1024.0};
    AlignCalibSlot& s = rec.vecSlots[0];                           // 20261005 ZJH 槽 0
    s.info.bValid = true;
    s.info.h.arrH = {0.089512, 0.000213, -0.054568, -0.000187, 0.089611, -0.040533, 0.000051, -0.000010, 1.0};   // 20261005 ZJH 样例量级的 H
    s.info.vBenchImage = Vec2{530.234836, 474.327389};
    s.info.vBenchPlatform = Vec2{-12.5, 3.25};
    s.info.axisBench = Axis3{10.0, 20.0, 0.5};
    for (int i = 0; i < kCalibMovePointCount; ++i) {               // 20261005 ZJH 12 个走位像点
        s.info.arrObjectImg[static_cast<std::size_t>(i)] = Vec2{500.0 + i * 3.25, 400.0 - i * 1.125};
    }
    s.bHasEvaluation = true;                                       // 20261005 ZJH 带评价
    s.evaluation.bGridOk = true;
    s.evaluation.dResolution = 0.0895;
    s.evaluation.dH0OverH4 = std::numeric_limits<double>::quiet_NaN();   // 20261005 ZJH 算不出的比值：落盘写 null、读回 NaN
    s.evaluationExtra.insert(QStringLiteral("row17"), 1.0);       // 20261005 ZJH 新版多出的评价行原样保留
    rec.extra.insert(QStringLiteral("bvCalibDMcode"), QJsonObject{{QStringLiteral("ImageWidth"), 752}});   // 20261005 ZJH 顶层未知键
    return rec;   // 20261005 ZJH 返回
}

// 20261005 ZJH 一份有内容的 SearchData（目标两个槽有效，带候补号与辅助点）
AlignSearchData richSearch(const AlignStoreShape& shape, double dBase) {
    AlignSearchData d = AlignSearchData::makeDefault(shape);   // 20261005 ZJH 形状正确
    REQUIRE(d.vecTarget.size() == shape.nPositionNum);         // 20261005 ZJH 取下标前确认长度
    for (int i = 0; i < shape.nPositionNum; ++i) {             // 20261005 ZJH 每个目标槽
        AlignSearchSlot& s = d.vecTarget[i];
        s.bValid = true;                                       // 20261005 ZJH 有效
        s.coord.vPos = Vec2{dBase + 602.679393, dBase + 316.306433};   // 20261005 ZJH 样例 SearchData 的目标 0 像点量级
        s.coord.dAngle = -0.030197;
        s.coord.arrAux[1] = Vec2{dBase, -dBase};
        s.coord.arrAuxAngle[1] = 12.5;
        s.axisPlatform = Axis3{dBase, 2.0 * dBase, 0.25};      // 20261005 ZJH 轴位槽
        s.nCandidate = i + 1;                                  // 20261005 ZJH 成功候补号
    }
    return d;   // 20261005 ZJH 返回
}

// 20261005 ZJH 建一个装好 3 个品种（品种 1 带标定与 SearchData）的数据目录，返回根目录
QString seedStore(const QTemporaryDir& tmp, const AlignStoreShape& shape) {
    const QString strRoot = AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0"));   // 20261005 ZJH <tmp>/align/WS0
    AlignDataStore store(strRoot, shape);                      // 20261005 ZJH 新仓库
    QString strErr;                                            // 20261005 ZJH 原因
    REQUIRE(store.load(&strErr));                              // 20261005 ZJH 空目录 = 空表
    REQUIRE(store.ensureProductCount(3, &strErr));             // 20261005 ZJH 建 3 个品种
    REQUIRE(store.editProducts([](AlignProductTable* pTable, QString*) {   // 20261005 ZJH 品种 1 换成有内容的
        pTable->vecProducts[1] = richProduct(1);
        pTable->nCurrentIndex = 1;
        pTable->extra.insert(QStringLiteral("futureTop"), QStringLiteral("t"));
        return true;
    }, &strErr));
    REQUIRE(store.saveCalib(1, richCalib(shape), &strErr));    // 20261005 ZJH 品种 1 的标定
    REQUIRE(store.saveSearchData(1, richSearch(shape, 1.0), &strErr));   // 20261005 ZJH 品种 1 的 SearchData
    return strRoot;   // 20261005 ZJH 返回根目录
}

}  // namespace

TEST_CASE("S-CFG-14 07-R-25: 品种表 load(save()) 恒等——全精度浮点、中文、25 组补偿、P2 原样字段与各层未知键") {
    QTemporaryDir tmp;                                         // 20261005 ZJH 一次性目录
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};                         // 20261005 ZJH 2 个位置、无扩展
    const QString strRoot = seedStore(tmp, shape);             // 20261005 ZJH 建数据
    const QByteArray baFile = fileBytes(strRoot + QStringLiteral("/products.json"));   // 20261005 ZJH 盘上字节
    REQUIRE_FALSE(baFile.isEmpty());
    AlignDataStore store2(strRoot, shape);                     // 20261005 ZJH 另一个实例从盘上读
    QString strErr;
    REQUIRE(store2.load(&strErr));
    const auto pTable = store2.products();                     // 20261005 ZJH 读回的品种表
    REQUIRE(pTable->vecProducts.size() == 3);
    const AlignProduct& p = pTable->vecProducts.at(1);         // 20261005 ZJH 有内容的那个
    const AlignProduct ref = richProduct(1);                   // 20261005 ZJH 原值
    CHECK(p.strName == ref.strName);                           // 20261005 ZJH 中文名
    CHECK(p.precision.dX == ref.precision.dX);                 // 20261005 ZJH 0.1+0.2 逐位相同（不是 0.3）
    CHECK(p.precision.dY == 1e-7);
    CHECK(p.precision.dD == 0.123456789012345);                // 20261005 ZJH 全精度（不像 BV 截成 6 位小数，S-CFG-04）
    CHECK(p.precision.nMaxTimes == 10);
    CHECK(p.precision.eType == PrecisionType::Platform);
    CHECK(p.arrOffset[24].dX == ref.arrOffset[24].dX);         // 20261005 ZJH 第 25 组
    CHECK(p.arrOffset[24].dD == ref.arrOffset[24].dD);
    CHECK(p.arrBenchOffset[7].dY == 14.0);                     // 20261005 ZJH 下料补偿
    CHECK(p.arrTargetFixOffset[3].dD == 0.75);                 // 20261005 ZJH 目标固定补偿
    CHECK(p.arrOffsetTip[2] == QStringLiteral("左偏"));        // 20261005 ZJH 备注
    CHECK(p.arrOffsetTip[0] == QStringLiteral("------"));      // 20261005 ZJH 缺省备注
    CHECK(p.offsetFlags.bSwapXY);
    CHECK(p.eOffsetCoord == OffsetCoordType::PlatformCoord);
    CHECK(p.solve.e2v2 == Align2v2Mode::AuxPosCenter);
    REQUIRE(p.vecChecks.size() >= 1);                          // 20261005 ZJH 取下标前确认长度
    CHECK(p.vecChecks.at(0).dTargetDisThreshold == 200.0);
    CHECK(p.vecChecks.at(0).extra.contains(QStringLiteral("futureCheck")));
    CHECK(p.target.arrCandidateValid[2]);
    REQUIRE(p.target.vecShutters.size() == 2);
    CHECK(p.target.vecShutters[1][2].dShutterMs == 12.5);
    REQUIRE(p.vecCameras.size() == 1);
    CHECK(p.vecCameras.at(0).optGamma.has_value());            // 20261005 ZJH 设了的可选项还在
    CHECK_FALSE(p.vecCameras.at(0).optGammaEnable.has_value());   // 20261005 ZJH 没设的仍是「未设」（切品种时不改相机这一项）
    CHECK(p.vecCameras.at(0).optTriggerMode.value_or(0) == -1);
    CHECK(p.extra.value(QStringLiteral("bvAlignPosSet")).toObject().value(QStringLiteral("eObjectAlignPos")).toInt() == 2);   // 20261005 ZJH P2 原样
    CHECK(pTable->extra.value(QStringLiteral("futureTop")).toString() == QStringLiteral("t"));   // 20261005 ZJH 顶层未知键
    CHECK(pTable->nCurrentIndex == 1);
    // 20261005 ZJH 恒等：读回的再序列化与盘上字节逐字相同（缩进格式）
    CHECK(QJsonDocument(pTable->toJson()).toJson(QJsonDocument::Indented) == baFile);
    // 20261005 ZJH 新品种的缺省（BV 新建品种）：名字 "------"、精度 0.01、次数 1、模板位置数 = 位置数、检查组 1 组
    const AlignProduct& p0 = pTable->vecProducts.at(0);
    CHECK(p0.strName == QStringLiteral("------"));
    CHECK(p0.precision.dX == 0.01);
    CHECK(p0.precision.nMaxTimes == 1);
    CHECK(p0.target.nPatNum == 2);
    CHECK(p0.vecChecks.size() == 1);
    CHECK(p0.vecCameras.isEmpty());                            // 20261005 ZJH 没有 Camera.xml
}

TEST_CASE("S-CFG-15 07-R-36: 标定 load(save()) 恒等——12 像点、H 行主序、评价表（算不出的 NaN 写 null 读回 NaN）、未知键") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    AlignDataStore store2(strRoot, shape);
    QString strErr;
    REQUIRE(store2.load(&strErr));
    const auto pRec = store2.calib(1);                         // 20261005 ZJH 品种 1 的标定
    REQUIRE(pRec != nullptr);
    const AlignCalibRecord ref = richCalib(shape);             // 20261005 ZJH 原值
    REQUIRE(pRec->vecSlots.size() == 2);                       // 20261005 ZJH N ×（1 + 0）= 2 个槽
    const AlignCalibSlot& s = pRec->vecSlots.at(0);
    CHECK(s.info.bValid);
    for (int i = 0; i < 9; ++i) {                              // 20261005 ZJH H 逐元素逐位相同
        CHECK(s.info.h.arrH[static_cast<std::size_t>(i)] == ref.vecSlots.at(0).info.h.arrH[static_cast<std::size_t>(i)]);
    }
    CHECK(s.info.arrObjectImg[11].dX == ref.vecSlots.at(0).info.arrObjectImg[11].dX);   // 20261005 ZJH 第 12 个像点
    CHECK(s.info.axisBench.dD == 0.5);
    CHECK(s.bHasEvaluation);
    CHECK(s.evaluation.bGridOk);
    CHECK(s.evaluation.dResolution == 0.0895);
    CHECK(std::isnan(s.evaluation.dH0OverH4));                 // 20261005 ZJH NaN 往返
    CHECK(s.evaluationExtra.contains(QStringLiteral("row17")));
    CHECK_FALSE(pRec->vecSlots.at(1).info.bValid);             // 20261005 ZJH 槽 1 未标定
    CHECK_FALSE(pRec->vecSlots.at(1).bHasEvaluation);
    REQUIRE(pRec->vecPositions.size() == 2);
    CHECK(pRec->vecPositions.at(0).param.poseStep.dDeg == 8.0);
    CHECK(pRec->vecPositions.at(1).param.poseStep.dX == 0.2);   // 20261005 ZJH 缺省步长 0.2（BV 构造缺省）
    CHECK(pRec->vecPositions.at(1).param.nRefineTimes == 3);
    CHECK(pRec->extra.contains(QStringLiteral("bvCalibDMcode")));
    CHECK(pRec->isCalibrated());
    // 20261005 ZJH 恒等：读回的再序列化与盘上字节逐字相同
    CHECK(QJsonDocument(pRec->toJson()).toJson(QJsonDocument::Indented) == fileBytes(store2.calibPath(1)));
    // 20261005 ZJH 没有文件的品种 = 未标定的缺省（同号 S-CFG-16：品种 0、2 也各有一份标定）
    const auto pRec0 = store2.calib(0);
    REQUIRE(pRec0 != nullptr);
    CHECK_FALSE(pRec0->isCalibrated());
    CHECK(pRec0->vecSlots.size() == 2);
    CHECK_FALSE(QFile::exists(store2.calibPath(0)));
    CHECK(store2.calib(3) == nullptr);                         // 20261005 ZJH 越界返回空
}

TEST_CASE("S-SNP-10 07-R-33: SearchData 往返——重启后 Valid、轴位槽、成功候补号都在（FTGT 后重启直接 FOBJ + FACO 的前提）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    AlignDataStore store2(strRoot, shape);                     // 20261005 ZJH 「重启」：新实例从盘上读
    QString strErr;
    REQUIRE(store2.load(&strErr));
    const auto pData = store2.searchData(1);
    REQUIRE(pData != nullptr);
    REQUIRE(pData->vecTarget.size() == 2);
    REQUIRE(pData->vecObject.size() == 2);
    CHECK(pData->vecTarget.at(0).bValid);                      // 20261005 ZJH 目标 OK 状态恢复
    CHECK(pData->vecTarget.at(1).nCandidate == 2);             // 20261005 ZJH 成功候补号
    CHECK(pData->vecTarget.at(0).coord.vPos.dX == 1.0 + 602.679393);
    CHECK(pData->vecTarget.at(0).coord.arrAuxAngle[1] == 12.5);
    CHECK(pData->vecTarget.at(1).axisPlatform.dY == 2.0);      // 20261005 ZJH 轴位槽
    CHECK_FALSE(pData->vecObject.at(0).bValid);                // 20261005 ZJH 对象没拍过
    CHECK(QJsonDocument(pData->toJson()).toJson(QJsonDocument::Indented) == fileBytes(store2.searchPath(1)));
    const auto pEmpty = store2.searchData(0);                  // 20261005 ZJH 没有文件 = 空缓存
    REQUIRE(pEmpty != nullptr);
    REQUIRE(pEmpty->vecTarget.size() == 2);
    CHECK_FALSE(pEmpty->vecTarget.at(0).bValid);
}

TEST_CASE("P2-2a S-CFG-14 S-SNP-13: 品种的自选点 / 对角模式 / 产品尺寸 / 八字 / 分区域补偿 / K-12 开关与 SearchData 的扩展槽、多目标槽 load(save()) 恒等；"
          "分区域补偿开着而行列非法时品种表读不进（不静默除零）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 1};                         // 20261006 ZJH 2 个位置、1 个扩展
    const QString strRoot = AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0"));
    {
        AlignDataStore store(strRoot, shape);
        QString strErr;
        REQUIRE(store.load(&strErr));
        REQUIRE(store.ensureProductCount(2, &strErr));
        REQUIRE(store.editProducts([](AlignProductTable* pTable, QString*) {
            AlignProduct& p = pTable->vecProducts[1];          // 20261006 ZJH 品种 1 的 P2-2a 字段全不是缺省
            p.solve.posSet.arrEnableObject = {true, false, true, false, false, false, false, false, false, true};
            p.solve.posSet.nTargetAngle = -1;                  // 20261006 ZJH 组合框为空时存 −1
            p.solve.posSet.bOnlyUsedTarget = false;
            p.solve.bFix5v5OffsetCirclePos4 = true;            // 20261006 ZJH K-12 余下的那个开关（自选点开关已删，D-112 勘误）
            p.nPositionMode = 1;
            p.size.dObjectL1 = 120.5;
            p.size.dTargetW2 = 0.1 + 0.2;
            p.size.bOffsetXYEnable = true;
            p.eightShape.bEnable = true;
            p.eightShape.nMode = 1;
            p.eightShape.dAngleDeg = 12.345678901;
            p.regionOffset.bEnable = true;
            p.regionOffset.nRows = 5;
            p.regionOffset.nCols = 5;
            p.regionOffset.dStartX = -3.5;
            p.regionOffset.nSearchType = 1;
            return true;
        }, &strErr));
        AlignSearchData d = AlignSearchData::makeDefault(shape);   // 20261006 ZJH 扩展 2 组 + 多目标 8 组
        AlignSearchExSlots ex;
        ex.vecTarget.resize(2);
        ex.vecObject.resize(2);
        d.vecEx = QVector<AlignSearchExSlots>(2, ex);
        d.vecEx[1].vecTarget[0].bValid = true;
        d.vecEx[1].vecTarget[0].coord.vPos = Vec2{321.5, 654.25};
        d.vecEx[1].vecObject[1].axisPlatform = Axis3{1.5, -2.5, 0.125};
        AlignSearchMultiTarget mt;
        mt.vecTarget.resize(2);
        d.vecMultiTarget = QVector<AlignSearchMultiTarget>(kBvMultiTargetMax, mt);
        d.vecMultiTarget[3].bOk = true;
        d.vecMultiTarget[3].vecTarget[1].coord.vPos = Vec2{900.5, 210.75};
        REQUIRE_MESSAGE(store.saveSearchData(1, d, &strErr), strErr.toStdString());
    }
    AlignDataStore store2(strRoot, shape);                     // 20261006 ZJH 「重启」
    QString strErr;
    REQUIRE_MESSAGE(store2.load(&strErr), strErr.toStdString());
    const AlignProduct* p = store2.products()->product(1);
    REQUIRE(p != nullptr);
    CHECK(p->solve.posSet.arrEnableObject[2]);
    CHECK_FALSE(p->solve.posSet.arrEnableObject[1]);
    CHECK(p->solve.posSet.arrEnableObject[9]);
    CHECK(p->solve.posSet.nTargetAngle == -1);
    CHECK_FALSE(p->solve.posSet.bOnlyUsedTarget);
    CHECK(p->solve.bFix5v5OffsetCirclePos4);
    CHECK(p->nPositionMode == 1);
    CHECK(p->size.dObjectL1 == 120.5);
    CHECK(p->size.dTargetW2 == 0.1 + 0.2);                    // 20261006 ZJH 全精度
    CHECK(p->size.bOffsetXYEnable);
    CHECK(p->eightShape.bEnable);
    CHECK(p->eightShape.nMode == 1);
    CHECK(p->eightShape.dAngleDeg == 12.345678901);
    CHECK(p->regionOffset.bEnable);
    CHECK(p->regionOffset.nRows == 5);
    CHECK(p->regionOffset.dStartX == -3.5);
    CHECK(p->regionOffset.nSearchType == 1);
    CHECK(QJsonDocument(store2.products()->toJson()).toJson(QJsonDocument::Indented) == fileBytes(strRoot + QStringLiteral("/products.json")));
    const auto pData = store2.searchData(1);
    REQUIRE(pData != nullptr);
    REQUIRE(pData->vecEx.size() == 2);
    REQUIRE(pData->vecEx[1].vecTarget.size() == 2);
    CHECK(pData->vecEx[1].vecTarget[0].bValid);
    CHECK(pData->vecEx[1].vecTarget[0].coord.vPos.dY == 654.25);
    CHECK(pData->vecEx[1].vecObject[1].axisPlatform.dD == 0.125);
    REQUIRE(pData->vecMultiTarget.size() == kBvMultiTargetMax);
    CHECK(pData->vecMultiTarget[3].bOk);
    CHECK_FALSE(pData->vecMultiTarget[2].bOk);
    CHECK(pData->vecMultiTarget[3].vecTarget[1].coord.vPos.dX == 900.5);
    CHECK(QJsonDocument(pData->toJson()).toJson(QJsonDocument::Indented) == fileBytes(store2.searchPath(1)));
    // 20261006 ZJH 没开扩展 / 多目标的数据不写这两个键（P1 文件格式不变）
    const auto pEmpty = store2.searchData(0);
    REQUIRE(pEmpty != nullptr);
    CHECK_FALSE(pEmpty->toJson().contains(QStringLiteral("multiTarget")));
    CHECK_FALSE(pEmpty->toJson().contains(QStringLiteral("ex")));
    // 20261006 ZJH 分区域补偿开着、行 × 列 = 30 > 25：load 报错点名，不当缺省
    QByteArray ba = fileBytes(strRoot + QStringLiteral("/products.json"));
    REQUIRE(ba.contains("\"rows\": 5"));
    ba.replace("\"rows\": 5", "\"rows\": 6");
    writeBytes(strRoot + QStringLiteral("/products.json"), ba);
    AlignDataStore store3(strRoot, shape);
    strErr.clear();
    CHECK_FALSE(store3.load(&strErr));
    CHECK(strErr.contains(QStringLiteral("regionOffset")));
}

TEST_CASE("P2-3 S-CFG-14 07 §6: 品种的虚拟对象使能 / 偏移表（变长、全精度）/ 位置虚拟四项 load(save()) 恒等、不再进未知键；"
          "缺省全关、偏移表空；位置虚拟模式越出 0..3、偏移表超过 64 项读不进（点名）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 1};                         // 20261006 ZJH 2 个位置、1 个扩展（偏移表 4 项）
    const QString strRoot = AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0"));
    {
        AlignDataStore store(strRoot, shape);
        QString strErr;
        REQUIRE(store.load(&strErr));
        REQUIRE(store.ensureProductCount(2, &strErr));
        const AlignProduct* p0 = store.products()->product(0);   // 20261006 ZJH 新建品种：缺省
        REQUIRE(p0 != nullptr);
        CHECK_FALSE(p0->bVirtualObjectEnable);
        CHECK(p0->vecVirtualObjectOffset.isEmpty());
        CHECK_FALSE(p0->positionVirtual.bObjectEnable);
        CHECK(p0->positionVirtual.nTargetMode == 0);
        REQUIRE(store.editProducts([](AlignProductTable* pTable, QString*) {
            AlignProduct& p = pTable->vecProducts[1];          // 20261006 ZJH 品种 1 的虚拟字段全不是缺省
            p.bVirtualObjectEnable = true;
            p.vecVirtualObjectOffset = {OffsetEntry{8.473808, -8.310079, 0.0}, OffsetEntry{-8.201499, -8.317946, 0.0},
                                        OffsetEntry{0.1 + 0.2, 0.0, 0.25}};
            p.positionVirtual.bObjectEnable = true;
            p.positionVirtual.bTargetEnable = true;
            p.positionVirtual.nObjectMode = 2;
            p.positionVirtual.nTargetMode = 3;
            return true;
        }, &strErr));
    }
    AlignDataStore store2(strRoot, shape);                     // 20261006 ZJH 「重启」
    QString strErr;
    REQUIRE_MESSAGE(store2.load(&strErr), strErr.toStdString());
    const AlignProduct* p = store2.products()->product(1);
    REQUIRE(p != nullptr);
    CHECK(p->bVirtualObjectEnable);
    REQUIRE(p->vecVirtualObjectOffset.size() == 3);
    CHECK(p->vecVirtualObjectOffset[0].dX == 8.473808);
    CHECK(p->vecVirtualObjectOffset[1].dY == -8.317946);
    CHECK(p->vecVirtualObjectOffset[2].dX == 0.1 + 0.2);       // 20261006 ZJH 全精度
    CHECK(p->vecVirtualObjectOffset[2].dD == 0.25);
    CHECK(p->positionVirtual.bObjectEnable);
    CHECK(p->positionVirtual.bTargetEnable);
    CHECK(p->positionVirtual.nObjectMode == 2);
    CHECK(p->positionVirtual.nTargetMode == 3);
    CHECK_FALSE(p->extra.contains(QStringLiteral("virtualObjectEnable")));   // 20261006 ZJH 有类型成员，不进未知键
    CHECK(QJsonDocument(store2.products()->toJson()).toJson(QJsonDocument::Indented) == fileBytes(strRoot + QStringLiteral("/products.json")));
    // 20261006 ZJH 位置虚拟模式 4：读不进、点名
    QByteArray ba = fileBytes(strRoot + QStringLiteral("/products.json"));
    REQUIRE(ba.contains("\"targetMode\": 3"));
    QByteArray baBad = ba;
    baBad.replace("\"targetMode\": 3", "\"targetMode\": 4");
    writeBytes(strRoot + QStringLiteral("/products.json"), baBad);
    AlignDataStore store3(strRoot, shape);
    strErr.clear();
    CHECK_FALSE(store3.load(&strErr));
    CHECK(strErr.contains(QStringLiteral("targetMode")));
    // 20261006 ZJH 偏移表 65 项：读不进、点名
    QJsonObject oTable = QJsonDocument::fromJson(ba).object();
    QJsonArray arrProducts = oTable.value(QStringLiteral("products")).toArray();
    QJsonObject oP1 = arrProducts.at(1).toObject();
    QJsonArray arrMany;
    for (int i = 0; i < 65; ++i) arrMany.append(QJsonArray{0.0, 0.0, 0.0});
    oP1.insert(QStringLiteral("virtualObjectOffsets"), arrMany);
    arrProducts.replace(1, oP1);
    oTable.insert(QStringLiteral("products"), arrProducts);
    writeBytes(strRoot + QStringLiteral("/products.json"), QJsonDocument(oTable).toJson(QJsonDocument::Indented));
    AlignDataStore store4(strRoot, shape);
    strErr.clear();
    CHECK_FALSE(store4.load(&strErr));
    CHECK(strErr.contains(QStringLiteral("virtualObjectOffsets")));
}

TEST_CASE("D-112 勘误：旧品种表里的 K-12 自选点开关 fix5v5OffsetCustom（已删）照常读进、读到即丢，不进未知键、写回不再出现；值类型不对仍点名拒读") {
    AlignProductTable table;   // 20261006 ZJH 一个缺省品种
    table.ensureCount(1, 5);
    QJsonObject o = table.toJson();   // 20261006 ZJH 写出
    QJsonArray arr = o.value(QStringLiteral("products")).toArray();
    REQUIRE(arr.size() == 1);
    QJsonObject prod = arr.at(0).toObject();
    REQUIRE_FALSE(prod.contains(QStringLiteral("fix5v5OffsetCustom")));   // 20261006 ZJH 新版不再写这个键
    prod.insert(QStringLiteral("fix5v5OffsetCustom"), true);               // 20261006 ZJH 模拟 P2-1 时写出的旧文件
    arr[0] = prod;
    o.insert(QStringLiteral("products"), arr);
    AlignProductTable loaded;   // 20261006 ZJH 读回
    QString strErr;
    REQUIRE_MESSAGE(AlignProductTable::fromJson(o, &loaded, &strErr), strErr.toStdString());
    REQUIRE(loaded.vecProducts.size() == 1);
    CHECK_FALSE(loaded.vecProducts[0].extra.contains(QStringLiteral("fix5v5OffsetCustom")));   // 20261006 ZJH 不当未知键带着
    const QJsonObject prodOut = loaded.toJson().value(QStringLiteral("products")).toArray().at(0).toObject();
    CHECK_FALSE(prodOut.contains(QStringLiteral("fix5v5OffsetCustom")));   // 20261006 ZJH 写回清掉
    // 20261006 ZJH 类型不对（不是布尔）：与其它键同样点名拒读
    prod.insert(QStringLiteral("fix5v5OffsetCustom"), QStringLiteral("yes"));
    arr[0] = prod;
    o.insert(QStringLiteral("products"), arr);
    strErr.clear();
    CHECK_FALSE(AlignProductTable::fromJson(o, &loaded, &strErr));
    CHECK(strErr.contains(QStringLiteral("fix5v5OffsetCustom")));
}

TEST_CASE("S-CFG-08 S-CFG-16 07-R-11 07-R-37: 品种只补不删（10→12 新增 011、012；改回 10 仍 12）；切品种只改当前号、标定同号") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    AlignDataStore store(AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0")), shape);
    QString strErr;
    REQUIRE(store.load(&strErr));
    CHECK(store.productCount() == 0);                          // 20261005 ZJH 空目录 = 空表
    REQUIRE(store.ensureProductCount(10, &strErr));            // 20261005 ZJH 建 10 个
    CHECK(store.productCount() == 10);
    REQUIRE(store.ensureProductCount(12, &strErr));            // 20261005 ZJH 调大到 12：补 011、012
    CHECK(store.productCount() == 12);
    REQUIRE(store.calib(11) != nullptr);                       // 20261005 ZJH 新品种也有（缺省）标定：同号
    REQUIRE(store.searchData(11) != nullptr);
    REQUIRE(store.ensureProductCount(10, &strErr));            // 20261005 ZJH 调回 10：不删
    CHECK(store.productCount() == 12);
    // 20261005 ZJH 编辑回调删品种：拒绝（删了会让标定与品种错号），内存不变
    CHECK_FALSE(store.editProducts([](AlignProductTable* pTable, QString*) { pTable->vecProducts.removeLast(); return true; }, &strErr));
    CHECK(strErr.contains(QStringLiteral("12")));
    CHECK(store.productCount() == 12);
    // 20261005 ZJH 切品种（FSPC）
    REQUIRE(store.setCurrentIndex(5, &strErr));
    CHECK(store.currentIndex() == 5);
    CHECK_FALSE(store.setCurrentIndex(12, &strErr));           // 20261005 ZJH 越界
    CHECK(store.currentIndex() == 5);
    // 20261005 ZJH 重启后当前号还在
    AlignDataStore store2(store.rootDir(), shape);
    REQUIRE(store2.load(&strErr));
    CHECK(store2.productCount() == 12);
    CHECK(store2.currentIndex() == 5);
    // 20261005 ZJH 值没变不写盘：文件修改时间不变（用字节比对 + 再写一次同值）
    const QByteArray baBefore = fileBytes(store2.productsPath());
    REQUIRE(store2.setCurrentIndex(5, &strErr));
    CHECK(fileBytes(store2.productsPath()) == baBefore);
}

TEST_CASE("S-RT-11 原子写: 写失败（目录被同名文件挡住 / 值非有限 / 号越界）时盘上原文件与内存快照都不动，不留临时文件") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    AlignDataStore store(strRoot, shape);
    QString strErr;
    REQUIRE(store.load(&strErr));
    const QStringList lstBefore = listFiles(strRoot);          // 20261005 ZJH 写之前的文件清单
    const QByteArray baProducts = fileBytes(store.productsPath());   // 20261005 ZJH 品种表原字节
    const auto pSnapshot = store.products();                   // 20261005 ZJH 写之前拿到的快照
    // 20261005 ZJH ① 补偿写 NaN：落盘前的校验拦下（点名到字段），文件与内存都不变
    CHECK_FALSE(store.setOffset(1, 3, OffsetEntry{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}, &strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("offsets[3]")));
    CHECK(fileBytes(store.productsPath()) == baProducts);
    CHECK(store.products() == pSnapshot);                      // 20261005 ZJH 同一个快照对象：没有发布
    // 20261005 ZJH ② 号越界
    CHECK_FALSE(store.setOffset(1, 25, OffsetEntry{}, &strErr));
    CHECK_FALSE(store.setOffset(3, 0, OffsetEntry{}, &strErr));
    // 20261005 ZJH ③ 目标路径 search/003.json 被一个同名目录占住：替换不了，品种 2 的 SearchData 仍是空缓存
    REQUIRE(QDir().mkpath(store.searchPath(2)));               // 20261005 ZJH 用同名目录挡路
    CHECK_FALSE(store.saveSearchData(2, richSearch(shape, 9.0), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE(store.searchData(2) != nullptr);
    REQUIRE(store.searchData(2)->vecTarget.size() == 2);
    CHECK_FALSE(store.searchData(2)->vecTarget.at(0).bValid);  // 20261005 ZJH 内存没发布
    REQUIRE(QDir().rmdir(store.searchPath(2)));                // 20261005 ZJH 移走挡路目录
    // 20261005 ZJH ④ 成功的写：发布新快照，旧快照不变（写时复制）
    REQUIRE(store.setOffset(1, 3, OffsetEntry{0.5, -0.5, 0.05}, &strErr));
    CHECK(store.products()->vecProducts.at(1).arrOffset[3].dX == 0.5);
    CHECK(pSnapshot->vecProducts.at(1).arrOffset[3].dX == richProduct(1).arrOffset[3].dX);   // 20261005 ZJH 旧快照纹丝不动
    // 20261005 ZJH 文件清单没有多出临时文件（QSaveFile 的临时文件都清掉了）；search/002.json 被挡住后没写出来，品种 1 的还在
    QStringList lstAfter = listFiles(strRoot);
    INFO("before=", lstBefore.join(QStringLiteral(",")).toStdString(), " after=", lstAfter.join(QStringLiteral(",")).toStdString());
    CHECK(lstAfter == lstBefore);
}

TEST_CASE("PLAN-P1-3-2 版本: 缺 version 按 1 读；比本程序新的拒读、拒覆盖；kind 不对拒读") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    AlignDataStore store(strRoot, shape);
    QString strErr;
    // 20261005 ZJH ① 去掉 version：按 1 读（有版本号之前的文件）
    QJsonObject o = QJsonDocument::fromJson(fileBytes(store.productsPath())).object();
    o.remove(QStringLiteral("version"));
    writeBytes(store.productsPath(), QJsonDocument(o).toJson());
    REQUIRE(store.load(&strErr));
    CHECK(store.productCount() == 3);
    // 20261005 ZJH ② version 99：拒读（点名版本），内存保持上一次成功的状态
    o.insert(QStringLiteral("version"), 99);
    const QByteArray baNewer = QJsonDocument(o).toJson();
    writeBytes(store.productsPath(), baNewer);
    CHECK_FALSE(store.load(&strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("99")));
    CHECK(store.productCount() == 3);
    // 20261005 ZJH ③ 盘上是更新版本存的：拒覆盖（引擎写补偿也不行），盘上字节不变
    CHECK_FALSE(store.setOffset(0, 0, OffsetEntry{1.0, 1.0, 1.0}, &strErr));
    CHECK(strErr.contains(QStringLiteral("99")));
    CHECK(fileBytes(store.productsPath()) == baNewer);
    CHECK_FALSE(AlignDataStore::writeAll(strRoot, shape, AlignStoreData{}, &strErr));   // 20261005 ZJH 整套写同样拒绝
    CHECK(fileBytes(store.productsPath()) == baNewer);
    // 20261005 ZJH ④ 把标定文件拷成品种表：kind 不对拒读
    writeBytes(store.productsPath(), fileBytes(store.calibPath(1)));
    CHECK_FALSE(store.load(&strErr));
    CHECK(strErr.contains(QStringLiteral("quartz.align.calib")));
}

TEST_CASE("S-CFG-17 07-R-35: 品种表或标定坏了 load 报错并保留原文件（不静默重建）；SearchData 坏了只告警、按空缓存起") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    AlignDataStore store(strRoot, shape);
    QString strErr;
    QStringList lstWarn;
    REQUIRE(store.load(&strErr, &lstWarn));
    CHECK(lstWarn.isEmpty());
    // 20261005 ZJH ① 标定文件写坏（截一半）：报错点名文件，原文件不动，内存保持上一次的
    const QByteArray baCalib = fileBytes(store.calibPath(1));
    const QByteArray baBroken = baCalib.left(baCalib.size() / 2);
    writeBytes(store.calibPath(1), baBroken);
    CHECK_FALSE(store.load(&strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("002.json")));        // 20261005 ZJH 品种下标 1 → 文件 002.json
    CHECK(fileBytes(store.calibPath(1)) == baBroken);          // 20261005 ZJH 原文件原样留着（没被缺省覆盖）
    REQUIRE(store.calib(1) != nullptr);
    CHECK(store.calib(1)->isCalibrated());                     // 20261005 ZJH 内存还是上次成功的
    writeBytes(store.calibPath(1), baCalib);                   // 20261005 ZJH 修好
    // 20261005 ZJH ② 品种表字段类型坏（maxTimes 写成字符串）：点名到品种与字段
    QJsonObject o = QJsonDocument::fromJson(fileBytes(store.productsPath())).object();
    const QByteArray baProducts = fileBytes(store.productsPath());
    QJsonArray arr = o.value(QStringLiteral("products")).toArray();
    QJsonObject oP = arr.at(2).toObject();
    oP.insert(QStringLiteral("maxTimes"), QStringLiteral("10"));
    arr[2] = oP;
    o.insert(QStringLiteral("products"), arr);
    writeBytes(store.productsPath(), QJsonDocument(o).toJson());
    CHECK_FALSE(store.load(&strErr));
    CHECK(strErr.contains(QStringLiteral("products[2](003).maxTimes")));
    writeBytes(store.productsPath(), baProducts);              // 20261005 ZJH 修好
    // 20261005 ZJH ③ 标定形状不对（位置数改成 4 后用旧标定）：报错不凑合
    AlignDataStore store4(strRoot, AlignStoreShape{4, 0});
    CHECK_FALSE(store4.load(&strErr));
    CHECK(strErr.contains(QStringLiteral("002.json")));
    // 20261005 ZJH ④ SearchData 坏了：只告警，按空缓存起，其它数据照常
    writeBytes(store.searchPath(1), QByteArray("{ not json"));
    lstWarn.clear();
    REQUIRE(store.load(&strErr, &lstWarn));
    REQUIRE(lstWarn.size() == 1);
    CHECK(lstWarn.at(0).contains(QStringLiteral("002.json")));
    REQUIRE(store.searchData(1) != nullptr);
    REQUIRE(store.searchData(1)->vecTarget.size() >= 1);       // 20261005 ZJH 取下标前确认长度
    CHECK_FALSE(store.searchData(1)->vecTarget.at(0).bValid);
    REQUIRE(store.calib(1) != nullptr);
    CHECK(store.calib(1)->isCalibrated());
}

TEST_CASE("S-CFG-17 X-15 写入口: 没加载或加载失败时一律拒写——坏标定导致 load 失败后 ensureProductCount 不得用缺省品种盖掉完好的 products.json") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);             // 20261005 ZJH 3 个品种、品种 1 有内容
    {
        AlignDataStore store(strRoot, shape);                  // 20261005 ZJH 改一组补偿并存一份标定，造出「有人工数据」的现场
        QString strErr;
        REQUIRE(store.load(&strErr));
        REQUIRE(store.setOffset(1, 3, OffsetEntry{1.25, -2.5, 0.75}, &strErr));
        REQUIRE(store.saveCalib(2, richCalib(shape), &strErr));
    }
    const QString strProducts = strRoot + QStringLiteral("/products.json");
    const QByteArray baProducts = fileBytes(strProducts);      // 20261005 ZJH 完好的品种表字节
    const QString strCalib2 = strRoot + QStringLiteral("/calib/003.json");
    const QByteArray baCalib2 = fileBytes(strCalib2);
    writeBytes(strCalib2, QByteArray("{ broken"));             // 20261005 ZJH 一份标定写坏
    {
        AlignDataStore store(strRoot, shape);                  // 20261005 ZJH ① load 失败 → 写一律拒绝
        QString strErr;
        CHECK_FALSE(store.isLoaded());
        CHECK_FALSE(store.load(&strErr));
        CHECK_FALSE(store.isLoaded());
        CHECK_FALSE(store.ensureProductCount(3, &strErr));     // 20261005 ZJH 启动顺序「load → 按品种数补齐」：补齐必须失败
        INFO("err=", strErr.toStdString());
        CHECK(strErr.contains(QStringLiteral("003.json")));    // 20261005 ZJH 报错带上次失败的原因与文件
        CHECK_FALSE(store.setOffset(1, 3, OffsetEntry{}, &strErr));
        CHECK_FALSE(store.setCurrentIndex(0, &strErr));
        CHECK_FALSE(store.saveSearchData(0, AlignSearchData::makeDefault(shape), &strErr));
        CHECK(fileBytes(strProducts) == baProducts);           // 20261005 ZJH 品种表逐字节不变
    }
    {
        AlignDataStore store(strRoot, shape);                  // 20261005 ZJH ② 根本没调 load：同样拒绝
        QString strErr;
        CHECK_FALSE(store.ensureProductCount(3, &strErr));
        CHECK(strErr.contains(QStringLiteral("load")));
        CHECK(fileBytes(strProducts) == baProducts);
    }
    writeBytes(strCalib2, baCalib2);                           // 20261005 ZJH 修好
    AlignDataStore store(strRoot, shape);                      // 20261005 ZJH ③ 修好后 load 成功：补偿还在，写恢复正常
    QString strErr;
    REQUIRE(store.load(&strErr));
    CHECK(store.isLoaded());
    REQUIRE(store.products()->vecProducts.size() == 3);
    CHECK(store.products()->vecProducts.at(1).arrOffset[3].dX == 1.25);
    CHECK(store.ensureProductCount(3, &strErr));
    CHECK(fileBytes(strProducts) == baProducts);               // 20261005 ZJH 品种数没变：不写盘
}

TEST_CASE("S-CFG-17 品种表不在而 calib/ 或 search/ 里有数据：load 按损坏报错，不当空表（否则下次写会用缺省品种重建）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    REQUIRE(QFile::remove(strRoot + QStringLiteral("/products.json")));   // 20261005 ZJH 品种表丢了，标定与 SearchData 还在
    AlignDataStore store(strRoot, shape);
    QString strErr;
    CHECK_FALSE(store.load(&strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("products.json")));
    CHECK_FALSE(store.ensureProductCount(3, &strErr));         // 20261005 ZJH 拒写
    CHECK_FALSE(QFile::exists(strRoot + QStringLiteral("/products.json")));   // 20261005 ZJH 没有凭空建一份
    // 20261005 ZJH 对照：目录里什么数据都没有 = 合法空表
    AlignDataStore storeEmpty(AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS9")), shape);
    REQUIRE(storeEmpty.load(&strErr));
    CHECK(storeEmpty.productCount() == 0);
}

TEST_CASE("S-RT-11 外部整套替换: 目录被别处整套替换（如 BV 导入）后，持有旧快照的实例拒写、不覆盖；重新 load 后放行") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    AlignDataStore store(strRoot, shape);                      // 20261005 ZJH 引擎手里的实例
    QString strErr;
    REQUIRE(store.load(&strErr));
    AlignStoreData data;                                       // 20261005 ZJH 外部导入的新整套：5 个品种
    data.products.ensureCount(5, shape.nPositionNum);
    data.products.vecProducts[0].strName = QStringLiteral("导入的");   // i18n: skip
    for (int i = 0; i < 5; ++i) {
        data.vecCalib.push_back(AlignCalibRecord::makeDefault(shape));
        data.vecSearch.push_back(AlignSearchData::makeDefault(shape));
    }
    REQUIRE(AlignDataStore::writeAll(strRoot, shape, data, &strErr));   // 20261005 ZJH 整套替换
    const QByteArray baImported = fileBytes(strRoot + QStringLiteral("/products.json"));
    const QByteArray baImportedCalib = fileBytes(store.calibPath(0));   // 20261005 ZJH 刚导入的标定 001
    CHECK_FALSE(store.setOffset(1, 3, OffsetEntry{9.0, 9.0, 9.0}, &strErr));   // 20261005 ZJH 旧快照（3 个品种）不能盖掉新的 5 个
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("重新加载")));        // i18n: skip
    CHECK_FALSE(store.saveCalib(0, richCalib(shape), &strErr));   // 20261005 ZJH 标定同样拒绝（会覆盖刚导入的标定）
    CHECK(fileBytes(strRoot + QStringLiteral("/products.json")) == baImported);
    CHECK(fileBytes(store.calibPath(0)) == baImportedCalib);
    REQUIRE(store.load(&strErr));                              // 20261005 ZJH 重新加载：看到新的 5 个
    CHECK(store.productCount() == 5);
    CHECK(store.setOffset(1, 3, OffsetEntry{9.0, 9.0, 9.0}, &strErr));
}

TEST_CASE("S-RT-11 回滚残局: 正式目录是空目录而 .old 完好 → load 恢复；正式目录缺 products.json 却有别的文件、.old 完好 → load 报错点名两处，不猜") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    const QByteArray baProducts = fileBytes(strRoot + QStringLiteral("/products.json"));
    REQUIRE(QDir().rename(strRoot, strRoot + QStringLiteral(".old")));   // 20261005 ZJH 旧整套在 .old
    REQUIRE(QDir().mkpath(strRoot));                           // 20261005 ZJH 正式目录是空的（回滚只删掉了新数据）
    {
        AlignDataStore store(strRoot, shape);
        QString strErr;
        QStringList lstWarn;
        REQUIRE(store.load(&strErr, &lstWarn));
        CHECK(lstWarn.size() == 1);
        CHECK(store.productCount() == 3);
        CHECK(fileBytes(strRoot + QStringLiteral("/products.json")) == baProducts);
    }
    REQUIRE(QDir().rename(strRoot, strRoot + QStringLiteral(".old")));   // 20261005 ZJH 再造：正式目录只剩半套新数据（没有品种表）
    writeBytes(strRoot + QStringLiteral("/calib/001.json"), QByteArray("{}"));
    AlignDataStore store(strRoot, shape);
    QString strErr;
    CHECK_FALSE(store.load(&strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(strRoot + QStringLiteral(".old")));  // 20261005 ZJH 点名旧数据在哪
    CHECK(fileBytes(strRoot + QStringLiteral(".old/products.json")) == baProducts);   // 20261005 ZJH 旧整套原样留着
}

TEST_CASE("S-RT-11 失败不留半套: writeAll 中途失败（第 3 个品种的标定含 NaN）正式目录逐字节不变、无临时目录残留；成功时整套替换") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    QStringList lstFilesBefore = listFiles(strRoot);           // 20261005 ZJH 旧整套的文件清单
    QStringList lstBytesBefore;                                // 20261005 ZJH 旧整套每个文件的字节
    for (const QString& strRel : lstFilesBefore) {
        lstBytesBefore << QString::fromLatin1(fileBytes(strRoot + QLatin1Char('/') + strRel).toBase64());
    }
    // 20261005 ZJH 新整套：4 个品种，第 3 个（下标 2）标定里塞 NaN → 写到它时失败（前面的 products.json、001、002 已写进旁路目录）
    AlignStoreData data;
    data.products.ensureCount(4, shape.nPositionNum);
    for (int i = 0; i < 4; ++i) {
        data.vecCalib.push_back(AlignCalibRecord::makeDefault(shape));
        data.vecSearch.push_back(AlignSearchData::makeDefault(shape));
    }
    REQUIRE(data.vecCalib.size() == 4);
    data.vecCalib[2].vecSlots[0].info.h.arrH[4] = std::numeric_limits<double>::quiet_NaN();
    QString strErr;
    CHECK_FALSE(AlignDataStore::writeAll(strRoot, shape, data, &strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("003.json")));        // 20261005 ZJH 点名到是哪一份
    CHECK(listFiles(strRoot) == lstFilesBefore);               // 20261005 ZJH 文件清单不变
    for (int i = 0; i < lstFilesBefore.size(); ++i) {          // 20261005 ZJH 每个文件逐字节不变
        CHECK(QString::fromLatin1(fileBytes(strRoot + QLatin1Char('/') + lstFilesBefore.at(i)).toBase64()) == lstBytesBefore.at(i));
    }
    CHECK_FALSE(QDir(strRoot + QStringLiteral(".staging")).exists());   // 20261005 ZJH 旁路目录清掉了
    CHECK_FALSE(QDir(strRoot + QStringLiteral(".old")).exists());
    // 20261005 ZJH 形状不对的整套：不碰磁盘直接拒绝
    AlignStoreData bad = data;
    bad.vecSearch.removeLast();
    CHECK_FALSE(AlignDataStore::writeAll(strRoot, shape, bad, &strErr));
    // 20261005 ZJH 修好 NaN 再写：整套替换（旧的 search/002.json 不再存在，新的 4 个品种都在）
    data.vecCalib[2].vecSlots[0].info.h.arrH[4] = 1.0;
    data.products.nCurrentIndex = 3;
    REQUIRE(AlignDataStore::writeAll(strRoot, shape, data, &strErr));
    CHECK_FALSE(QDir(strRoot + QStringLiteral(".staging")).exists());
    CHECK_FALSE(QDir(strRoot + QStringLiteral(".old")).exists());
    AlignDataStore store(strRoot, shape);
    REQUIRE(store.load(&strErr));
    CHECK(store.productCount() == 4);
    CHECK(store.currentIndex() == 3);
    CHECK_FALSE(store.calib(1)->isCalibrated());               // 20261005 ZJH 旧的品种 1 标定被新整套替换
    CHECK(listFiles(strRoot).size() == 9);                     // 20261005 ZJH products.json + 4 标定 + 4 SearchData
}

TEST_CASE("S-RT-11 中断恢复: 进程死在整套写的两次改名之间（只剩 .old 与 .staging）时，load 恢复为写入前的整套并告警") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    const QString strRoot = seedStore(tmp, shape);
    const QByteArray baProducts = fileBytes(strRoot + QStringLiteral("/products.json"));
    // 20261005 ZJH 模拟中断：正式目录已改名为 .old，旁路目录里只写了一半
    REQUIRE(QDir().rename(strRoot, strRoot + QStringLiteral(".old")));
    writeBytes(strRoot + QStringLiteral(".staging/products.json"), QByteArray("{ half"));
    AlignDataStore store(strRoot, shape);
    QString strErr;
    QStringList lstWarn;
    REQUIRE(store.load(&strErr, &lstWarn));
    CHECK(lstWarn.size() == 1);                                // 20261005 ZJH 告诉调用方发生过恢复
    CHECK(store.productCount() == 3);                          // 20261005 ZJH 旧整套回来了
    CHECK(store.calib(1)->isCalibrated());
    CHECK(fileBytes(strRoot + QStringLiteral("/products.json")) == baProducts);
    CHECK_FALSE(QDir(strRoot + QStringLiteral(".old")).exists());
    CHECK_FALSE(QDir(strRoot + QStringLiteral(".staging")).exists());   // 20261005 ZJH 没写完的新整套丢弃
}

TEST_CASE("S-RT-11 线程契约: 引擎线程写补偿与 SearchData、界面线程切品种、三个读线程并发读——快照永不撕裂，发布后盘上与内存一致") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};
    AlignDataStore store(AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0")), shape);
    QString strErr;
    REQUIRE(store.load(&strErr));
    REQUIRE(store.ensureProductCount(3, &strErr));
    constexpr int kWrites = 30;                                // 20261005 ZJH 引擎写多少轮（每次提交都刷盘，约 25 ms 一次；30 轮足够与读线程交错）
    std::atomic<bool> bStop{false};                            // 20261005 ZJH 读线程停止标志
    std::atomic<int> nWriteFail{0};                            // 20261005 ZJH 写失败计数（doctest 断言不跨线程，回主线程再查）
    std::atomic<int> nTorn{0};                                 // 20261005 ZJH 读到撕裂快照的次数
    std::atomic<int> nBackwards{0};                            // 20261005 ZJH 读到的版本倒退的次数
    std::atomic<int> nReads{0};                                // 20261005 ZJH 读了多少次
    // 20261005 ZJH 引擎线程：每轮把品种 0 的 25 组补偿与名字整体改成 k（一次 editProducts），再写品种 1 的 SearchData 全部槽为 k
    std::thread engine([&]() {
        for (int k = 1; k <= kWrites; ++k) {
            QString strLocalErr;
            const bool bOk1 = store.editProducts([k](AlignProductTable* pTable, QString*) {
                AlignProduct& p = pTable->vecProducts[0];
                for (OffsetEntry& e : p.arrOffset) {
                    e = OffsetEntry{static_cast<double>(k), static_cast<double>(k), static_cast<double>(k)};
                }
                p.strName = QString::number(k);
                return true;
            }, &strLocalErr);
            AlignSearchData d = AlignSearchData::makeDefault(shape);
            for (AlignSearchSlot& s : d.vecTarget) {
                s.bValid = true;
                s.coord.vPos = Vec2{static_cast<double>(k), static_cast<double>(k)};
                s.axisPlatform = Axis3{static_cast<double>(k), static_cast<double>(k), static_cast<double>(k)};
            }
            const bool bOk2 = store.saveSearchData(1, d, &strLocalErr);
            if (!bOk1 || !bOk2) {
                nWriteFail.fetch_add(1);
            }
        }
    });
    // 20261005 ZJH 界面线程：来回切当前品种（与引擎的写在写锁上串行）
    std::thread ui([&]() {
        for (int i = 0; i < kWrites / 2; ++i) {
            QString strLocalErr;
            if (!store.setCurrentIndex(i % 3, &strLocalErr)) {
                nWriteFail.fetch_add(1);
            }
        }
    });
    // 20261005 ZJH 三个读线程：每次拿快照，检查内部一致（25 组补偿同值且等于名字）、版本不倒退
    std::vector<std::thread> vecReaders;
    for (int r = 0; r < 3; ++r) {
        vecReaders.emplace_back([&]() {
            int nLastK = 0;   // 20261005 ZJH 本读线程见过的最大版本
            while (!bStop.load()) {
                const auto pTable = store.products();
                const AlignProduct& p = pTable->vecProducts.at(0);
                const double dK = p.arrOffset[0].dX;
                bool bConsistent = true;
                for (const OffsetEntry& e : p.arrOffset) {
                    if (e.dX != dK || e.dY != dK || e.dD != dK) {
                        bConsistent = false;
                    }
                }
                const int nK = static_cast<int>(dK);
                if (nK != 0 && p.strName != QString::number(nK)) {   // 20261005 ZJH 名字与补偿来自同一次写
                    bConsistent = false;
                }
                const auto pData = store.searchData(1);
                if (pData && pData->vecTarget.size() == 2 &&
                    (pData->vecTarget.at(0).coord.vPos.dX != pData->vecTarget.at(1).axisPlatform.dD)) {   // 20261005 ZJH 同一份 SearchData 的两个槽同一个 k
                    bConsistent = false;
                }
                if (!bConsistent) {
                    nTorn.fetch_add(1);
                }
                if (nK < nLastK) {
                    nBackwards.fetch_add(1);
                }
                nLastK = std::max(nLastK, nK);
                nReads.fetch_add(1);
                std::this_thread::yield();   // 20261005 ZJH 让出时间片：读线程别把写线程饿着
            }
        });
    }
    engine.join();                     // 20261005 ZJH 等引擎写完
    ui.join();                         // 20261005 ZJH 等界面写完
    bStop.store(true);                 // 20261005 ZJH 停读线程
    for (std::thread& t : vecReaders) {
        t.join();
    }
    CHECK(nWriteFail.load() == 0);     // 20261005 ZJH 并发写都成功（串行化，不互相覆盖）
    CHECK(nTorn.load() == 0);          // 20261005 ZJH 没有任何一次读到撕裂的快照
    CHECK(nBackwards.load() == 0);     // 20261005 ZJH 版本不倒退
    CHECK(nReads.load() > 0);          // 20261005 ZJH 读线程真的跑了
    // 20261005 ZJH 最后一次发布的内容 = 盘上内容（重启后看到的就是最后一次成功的写）
    const auto pFinal = store.products();
    REQUIRE(pFinal->vecProducts.size() == 3);
    CHECK(pFinal->vecProducts.at(0).arrOffset[24].dX == static_cast<double>(kWrites));
    AlignDataStore store2(store.rootDir(), shape);
    REQUIRE(store2.load(&strErr));
    CHECK(bytesOf(store2.products()->toJson()) == bytesOf(pFinal->toJson()));
    REQUIRE(store2.searchData(1) != nullptr);
    CHECK(bytesOf(store2.searchData(1)->toJson()) == bytesOf(store.searchData(1)->toJson()));
    // 20261005 ZJH 目录里只有正式文件，没有 QSaveFile 的临时文件残留
    const QStringList lstFiles = listFiles(store.rootDir());
    INFO("files=", lstFiles.join(QStringLiteral(",")).toStdString());
    CHECK(lstFiles == QStringList{QStringLiteral("products.json"), QStringLiteral("search/002.json")});
}

TEST_CASE("S-CFG-15 形状: 标定 / SearchData 组数与工位形状不一致拒存（位置数改过的旧数据不凑合用）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 1};                         // 20261005 ZJH 2 个位置、1 个扩展 → 结果槽 4 个
    AlignDataStore store(AlignDataStore::dirFor(tmp.path(), QStringLiteral("WS0")), shape);
    QString strErr;
    REQUIRE(store.load(&strErr));
    REQUIRE(store.ensureProductCount(1, &strErr));
    REQUIRE(store.calib(0) != nullptr);
    CHECK(store.calib(0)->vecSlots.size() == 4);               // 20261005 ZJH 缺省记录按形状建
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(AlignStoreShape{2, 0});   // 20261005 ZJH 少了扩展槽
    CHECK_FALSE(store.saveCalib(0, rec, &strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("4")));
    CHECK_FALSE(QFile::exists(store.calibPath(0)));            // 20261005 ZJH 没写出任何东西
    CHECK(store.saveCalib(0, AlignCalibRecord::makeDefault(shape), &strErr));
    CHECK_FALSE(store.saveSearchData(0, AlignSearchData::makeDefault(AlignStoreShape{3, 0}), &strErr));
    CHECK_FALSE(store.saveCalib(1, AlignCalibRecord::makeDefault(shape), &strErr));   // 20261005 ZJH 没有这个品种：不能有孤儿标定
}

#ifdef _WIN32
// 20261029 ZJH 全仓审核 A1-5：品种表原子提交之后紧接着重算指纹，那一刻文件被别的程序短暂独占（如杀毒软件扫新文件）时读不到——
// 修前指纹被置空，此后盘上指纹恒不为空、和空值比不上，本实例之后的每一次写（FOFS / FSPC / 尺寸复核落盘 / 拍照后存 SearchData）
// 都报「在本程序之外被改过」，直到重新 load；而盘上与内存其实都是本实例刚写的那一份
TEST_CASE("A1-5 审核 品种表写完、重算指纹那一刻文件被别的程序短暂独占：指纹不置空，之后的写照常放行") {
    QTemporaryDir tmp;                                          // 20261029 ZJH 一次性目录
    REQUIRE(tmp.isValid());
    const AlignStoreShape shape{2, 0};                          // 20261029 ZJH 2 个位置、无扩展
    AlignDataStore store(tmp.path() + QStringLiteral("/WS0"), shape);   // 20261029 ZJH 新仓库
    QString strErr;                                             // 20261029 ZJH 原因
    REQUIRE_MESSAGE(store.load(&strErr), strErr.toStdString());  // 20261029 ZJH 空目录 = 空表
    REQUIRE_MESSAGE(store.ensureProductCount(2, &strErr), strErr.toStdString());   // 20261029 ZJH 先有一份品种表（指纹正常记下）
    const std::wstring wstrPath = QDir::toNativeSeparators(store.productsPath()).toStdWString();   // 20261029 ZJH products.json 的本地路径
    std::thread thRelease;                                      // 20261029 ZJH 稍后放手的线程（模拟杀毒软件扫完放开）
    bool bLocked = false;                                       // 20261029 ZJH 钩子里真独占到了（前提成立）
    // 20261029 ZJH 钩子：落盘刚完成就以「不共享」打开 products.json（别人读写删都打不开），60 ms 后由另一条线程关掉
    store.setAfterProductsWriteForTest([&] {
        const HANDLE hFile = CreateFileW(wstrPath.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        bLocked = (hFile != INVALID_HANDLE_VALUE);              // 20261029 ZJH 拿到了独占句柄
        // 20261029 ZJH 拿到了才安排放手
        if (bLocked) {
            thRelease = std::thread([hFile] {
                std::this_thread::sleep_for(std::chrono::milliseconds(60));   // 20261029 ZJH 占 60 ms
                CloseHandle(hFile);                                            // 20261029 ZJH 放手
            });
        }
    });
    const bool bFirst = store.setCurrentIndex(1, &strErr);      // 20261029 ZJH 这一次写在提交后撞上独占
    // 20261029 ZJH 等放手线程收尾（句柄一定关掉，免得下面的写与临时目录清理被它挡住）
    if (thRelease.joinable()) {
        thRelease.join();
    }
    store.setAfterProductsWriteForTest({});                     // 20261029 ZJH 摘掉钩子
    REQUIRE(bLocked);                                           // 20261029 ZJH 前提：确实独占到了
    REQUIRE_MESSAGE(bFirst, strErr.toStdString());              // 20261029 ZJH 写本身成功（落盘在独占之前）
    // 20261029 ZJH 之后的写：盘上与内存都是本实例刚写的那份，必须放行（修前指纹被置空，这里报「在本程序之外被改过」）
    CHECK_MESSAGE(store.setCurrentIndex(0, &strErr), strErr.toStdString());
    CHECK(store.currentIndex() == 0);                           // 20261029 ZJH 改成了
}
#endif
