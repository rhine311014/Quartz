#pragma once
// 20260930 ZJH P7（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md 裁定 P7-i）：DL 用例共用的小助手——
// 拿 HALCON 自带的预训练模型现场拼一个交付包（临时目录：model.hdl + manifest.json），跑 CPU；不依赖 GPU 与姊妹项目的目录。
// 三个节点的用例各自 #include，全部 inline
#include <HalconCpp.h>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace dltest {

// 20260930 ZJH HALCON 自带模型的完整路径；没装（没有 $HALCONROOT/dl/<名>）返回空串，调用方跳过
inline QString halconModel(const char* szFile) {
    const QString strPath = qEnvironmentVariable("HALCONROOT") + QStringLiteral("/dl/") + QString::fromLatin1(szFile);
    return QFile::exists(strPath) ? strPath : QString();
}

// 20260930 ZJH 写清单（写完把修改时间往后拨 nBumpSec 秒：同一目录改写清单时「清单改了」认得出，不靠两次写之间碰巧隔了一毫秒）
inline bool writeManifest(const QString& strDir, const QJsonObject& o, int nBumpSec = 0) {
    QFile f(strDir + QStringLiteral("/manifest.json"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(o).toJson());
    f.close();
    if (nBumpSec == 0) return true;
    QFile g(strDir + QStringLiteral("/manifest.json"));
    return g.open(QIODevice::ReadWrite) && g.setFileTime(QDateTime::currentDateTime().addSecs(nBumpSec), QFileDevice::FileModificationTime);
}

// 20260930 ZJH 拼包：拷模型、读它自己的输入参数写清单（姊妹项目导出时也是这么取的）。arrNames 为空 = 按模型的 class_ids 个数起名「类0 … 类N」。
// 返回写进去的清单（用例改字段后用 writeManifest 重写）；失败返回空对象
inline QJsonObject makePackage(const QString& strDir, const QString& strHdl, const char* szKind, QJsonArray arrNames = {}) {
    using namespace HalconCpp;
    if (!QFile::copy(strHdl, strDir + QStringLiteral("/model.hdl"))) return {};
    HTuple hvModel, htW, htH, htC, htMin, htMax;
    ReadDlModel(HTuple(strHdl.toUtf8().constData()), &hvModel);
    GetDlModelParam(hvModel, "image_width", &htW);
    GetDlModelParam(hvModel, "image_height", &htH);
    GetDlModelParam(hvModel, "image_num_channels", &htC);
    GetDlModelParam(hvModel, "image_range_min", &htMin);
    GetDlModelParam(hvModel, "image_range_max", &htMax);
    if (arrNames.isEmpty()) {
        try {
            HTuple htIds;
            GetDlModelParam(hvModel, "class_ids", &htIds);
            for (Hlong i = 0; i < htIds.Length(); ++i) arrNames.append(QStringLiteral("类%1").arg(i));
        } catch (const HException&) {
            arrNames.append(QStringLiteral("缺陷"));   // 异常检测模型没有类别：姊妹项目也只写一个「缺陷」
        }
    }
    const QJsonObject o{{QStringLiteral("qdl_version"), QStringLiteral("1")}, {QStringLiteral("name"), QStringLiteral("用例包")},
                        {QStringLiteral("kind"), QString::fromLatin1(szKind)}, {QStringLiteral("weight_file"), QStringLiteral("model.hdl")},
                        {QStringLiteral("format"), QStringLiteral("hdl")}, {QStringLiteral("precision"), QStringLiteral("float32")},
                        {QStringLiteral("class_names"), arrNames},
                        {QStringLiteral("input_width"), static_cast<int>(htW.I())}, {QStringLiteral("input_height"), static_cast<int>(htH.I())},
                        {QStringLiteral("input_channels"), static_cast<int>(htC.I())},
                        {QStringLiteral("range_min"), htMin.D()}, {QStringLiteral("range_max"), htMax.D()}, {QStringLiteral("preprocess"), QString()},
                        {QStringLiteral("build_environment"), QJsonObject{{QStringLiteral("device_name"), QString()}, {QStringLiteral("tensorrt_version"), QString()}}}};
    return writeManifest(strDir, o) ? o : QJsonObject{};
}

// 20260930 ZJH 一张灰度图：左半 0、右半 nRight（byte）
inline HalconCpp::HImage halfImage(int nW, int nH, int nRight) {
    using namespace HalconCpp;
    HImage hoImg;
    hoImg.GenImageConst("byte", nW, nH);
    HRegion hoRight;
    hoRight.GenRectangle1(0.0, static_cast<double>(nW / 2), static_cast<double>(nH - 1), static_cast<double>(nW - 1));
    return hoRight.PaintRegion(hoImg, static_cast<double>(nRight), "fill");
}

}   // namespace dltest
