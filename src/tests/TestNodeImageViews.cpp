// 20260925 ZJH B5：预览「底图 / 输入 / 输出」的可切选项——输入取 imageFrom 而不是底图；输出按算子声明顺序、只列这一轮写出的
#include <doctest/doctest.h>
#include "NodeImageViews.h"
#include <QMetaType>

using namespace quartz;
using namespace quartz::ui;

namespace {
abi::FieldDesc imgField(const QString& strName, const QString& strDisplay) {
    abi::FieldDesc fd;
    fd.strName = strName;
    fd.strDisplay = strDisplay;
    fd.nType = QMetaType::UnknownType;   // 出图字段的约定类型
    return fd;
}
vision::FlowNode node(const QString& strName, const QString& strType, const QString& strFrom) {
    vision::FlowNode n;
    n.strName = strName;
    n.strType = strType;
    if (!strFrom.isNull()) n.params.set("imageFrom", strFrom);
    return n;
}
}

TEST_CASE("B5 底图键: 第一个图像源，名字不写死") {
    vision::Flow f;
    f.nodes = {node("预处理", "Preprocess", "相机A.image"), node("相机A", "ImageSource", QString()), node("相机B", "ImageSource", QString())};
    CHECK(baseImageKey(f) == QStringLiteral("相机A.image"));
    vision::Flow empty;
    empty.nodes = {node("预处理", "Preprocess", "x.image")};
    CHECK(baseImageKey(empty).isEmpty());
}

TEST_CASE("B5 可切选项: 输入取 imageFrom，读底图时不单列") {
    const QString strBase = QStringLiteral("图像源.image");
    const QSet<QString> setKeys = {strBase, QStringLiteral("预处理.image"), QStringLiteral("去模糊.image")};
    const QVector<abi::FieldDesc> vecFields = {imgField("image", "图像")};

    // 预处理读的是底图：没有单独的「输入」，输出列自己那张
    const NodeImageViews pre = nodeImageViews(node("预处理", "Preprocess", strBase), vecFields, setKeys, strBase);
    CHECK(pre.strInputKey.isEmpty());
    REQUIRE(pre.vecOutputs.size() == 1);
    CHECK(pre.vecOutputs[0].strKey == QStringLiteral("预处理.image"));
    CHECK(pre.vecOutputs[0].strDisplay == QStringLiteral("图像"));

    // 去模糊读预处理的输出：「输入」就是那张，不是底图（验收场景）
    const NodeImageViews deblur = nodeImageViews(node("去模糊", "Deblur", "预处理.image"), vecFields, setKeys, strBase);
    CHECK(deblur.strInputKey == QStringLiteral("预处理.image"));
    REQUIRE(deblur.vecOutputs.size() == 1);

    // 输入那张这一轮没有（上游失败 / 没跑到）：不列——列了点下去是空的
    const NodeImageViews missing = nodeImageViews(node("去模糊", "Deblur", "不存在.image"), vecFields, setKeys, strBase);
    CHECK(missing.strInputKey.isEmpty());

    // 一串键（景深融合、光度立体）取第一个，空格照样容忍
    const NodeImageViews multi = nodeImageViews(node("融合", "Edof", " 预处理.image , 去模糊.image"), {}, setKeys, strBase);
    CHECK(multi.strInputKey == QStringLiteral("预处理.image"));

    // 不吃图的节点（判定）：没有 imageFrom，也没有出图字段
    const NodeImageViews judge = nodeImageViews(node("判定", "Judge", QString()), {}, setKeys, strBase);
    CHECK(judge.strInputKey.isEmpty());
    CHECK(judge.vecOutputs.isEmpty());
}

TEST_CASE("B5 可切选项: 输出按声明顺序、只列写出来的；图像源自己那张就是底图") {
    const QString strBase = QStringLiteral("图像源.image");
    // 光度立体：声明四张，这一轮只写了反照率与行分量（法线没勾）
    const QVector<abi::FieldDesc> vecPhoto = {imgField("albedo", "反照率图"), imgField("height", "高度场"),
                                              imgField("nrow", "法线·行分量"), imgField("ncol", "")};
    const QSet<QString> setKeys = {strBase, QStringLiteral("光度.nrow"), QStringLiteral("光度.albedo"), QStringLiteral("光度.ncol")};
    const NodeImageViews photo = nodeImageViews(node("光度", "Photometric", strBase), vecPhoto, setKeys, strBase);
    REQUIRE(photo.vecOutputs.size() == 3);
    CHECK(photo.vecOutputs[0].strDisplay == QStringLiteral("反照率图"));   // 顺序按声明，不按键集合
    CHECK(photo.vecOutputs[1].strDisplay == QStringLiteral("法线·行分量"));
    CHECK(photo.vecOutputs[2].strDisplay == QStringLiteral("ncol"));        // 没有中文名：退回字段名

    // 图像源：它的 image 就是底图，不单列
    const NodeImageViews src = nodeImageViews(node("图像源", "ImageSource", QString()), {imgField("image", "图像")}, setKeys, strBase);
    CHECK(src.vecOutputs.isEmpty());
    CHECK(src.strInputKey.isEmpty());
}
