// 20260920 ZJH 多模板清单纯逻辑层的用例（用户 09-20「把多模板一起做进来」）。
//
// 这一组钉四件事，每一件都对应一种真会发生的错法：
//   ① **序列化逐字稳定**——算子侧 modelBuildInputsDiffer 比的是 templates **整串**。
//      序列化只要不稳，用户打开一次建模页、什么都不改、再关掉，就会被判「建模输入变了」。
//      有了增量重训之后代价不再是分钟级，但那仍然是一次无中生有的磁盘往返与一条假的"改过"痕迹；
//   ② **坏 JSON 不能静默清空**——打开一个手敲坏了的方案，清单显示为空、保存之后模板就真没了，
//      这是本层最该防的一条；
//   ③ **校验规则与算子侧同一套**——界面放行、算子拒绝（或反过来）会让用户看到两句互相矛盾的话；
//   ④ **键名契约**——界面这边是第二份实现，键名与算子侧一个字母都不能差。
#include <doctest/doctest.h>

#include "TemplateList.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace quartz::ui;

namespace {
// 造一份条目，省掉每条用例里的样板
TemplateItem mk(const QString& strName, const QString& strRef, double dR1 = 10, double dC1 = 20,
                double dR2 = 30, double dC2 = 40) {
    TemplateItem it;
    it.strName = strName;
    it.strRefImage = strRef;
    it.roiModel = QVariantMap{{QStringLiteral("r1"), dR1}, {QStringLiteral("c1"), dC1},
                              {QStringLiteral("r2"), dR2}, {QStringLiteral("c2"), dC2}};
    return it;
}
}   // namespace

TEST_CASE("TemplateList 09-20: 序列化逐字稳定，parse/serialize 往返恒等") {
    QVector<TemplateItem> vec{mk(QStringLiteral("方件"), QStringLiteral("E:/a/one.png")),
                              mk(QStringLiteral("圆件"), QStringLiteral("E:/a/two.png"), 1, 2, 3, 4)};
    vec[1].bOn = false;
    vec[1].strMaskFile = QStringLiteral("E:/a/two.mask.hobj");

    const QString strOnce = serializeTemplates(vec);
    REQUIRE_FALSE(strOnce.isEmpty());

    // ① 同一份条目表反复序列化，结果**逐字相同**
    CHECK(serializeTemplates(vec) == strOnce);

    // ① 的要害：往返恒等。序列化 → 解析 → 再序列化，必须回到同一串。
    // 少了这一条，「打开建模页什么都不改」也会把参数改掉
    QString strErr;
    const QVector<TemplateItem> vecBack = parseTemplates(strOnce, &strErr);
    CHECK(strErr.isEmpty());
    REQUIRE(vecBack.size() == 2);
    CHECK(serializeTemplates(vecBack) == strOnce);

    // 字段确实原样回来了（往返恒等也可能是"两边都丢了同样的东西"）
    CHECK(vecBack[0].strName == QStringLiteral("方件"));
    CHECK(vecBack[0].bOn);
    CHECK(vecBack[0].strRefImage == QStringLiteral("E:/a/one.png"));
    CHECK(vecBack[0].roiModel.value(QStringLiteral("r1")).toDouble() == doctest::Approx(10));
    CHECK(vecBack[0].roiModel.value(QStringLiteral("c2")).toDouble() == doctest::Approx(40));
    CHECK_FALSE(vecBack[1].bOn);
    CHECK(vecBack[1].strMaskFile == QStringLiteral("E:/a/two.mask.hobj"));
    // 空的可选键**一个都不写**：写成空串会让同一份条目产生两种串，往返就不恒等了
    CHECK_FALSE(strOnce.contains(QStringLiteral("clutterFile")));

    // 20260920 ZJH 空表 → **空串**而不是 "[]"。空串的含义是「回到单模板」，
    // 而 "[]" 会被算子侧当成「配了列表却一份都没有」而拒绝——用户删掉最后一份走的正是这条路
    CHECK(serializeTemplates({}).isEmpty());
}

TEST_CASE("TemplateList 09-20: 坏 JSON 报原因而不是静默清空") {
    QString strErr;

    // ② 空串是合法的「单模板」，不是错误
    CHECK(parseTemplates(QString(), &strErr).isEmpty());
    CHECK(strErr.isEmpty());

    // 语法坏了：要报出来，而且话里得带位置——现场手敲坏一串 JSON 时，
    //「第几个字符附近」比「格式错误」有用得多
    strErr.clear();
    CHECK(parseTemplates(QStringLiteral("[{\"name\":\"甲\",}]"), &strErr).isEmpty());
    CHECK_FALSE(strErr.isEmpty());
    INFO("语法错的提示：" << strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("JSON")));
    CHECK(strErr.contains(QStringLiteral("位置")));

    // 是合法 JSON 但不是数组：单独报，别混进上一条
    strErr.clear();
    CHECK(parseTemplates(QStringLiteral("{\"name\":\"甲\"}"), &strErr).isEmpty());
    CHECK(strErr.contains(QStringLiteral("数组")));

    // 缺 on 键按**启用**：手写 JSON 少打一个键不该让一份模板静默消失
    strErr.clear();
    const QVector<TemplateItem> vec = parseTemplates(QStringLiteral(R"([{"name":"甲","refImage":"a.png"}])"), &strErr);
    CHECK(strErr.isEmpty());
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].bOn);
    // 缺 modelRoi 时四个角都是 0（而不是缺键）——序列化那一步就不会再少写字段，往返仍恒等
    CHECK(vec[0].roiModel.size() == 4);
}

TEST_CASE("TemplateList 09-20: 校验规则与算子侧同一套") {
    QString strErr;

    // 空表 = 回到单模板，合法
    CHECK(validateList({}, &strErr));

    // 名字为空
    QVector<TemplateItem> vecNoName{mk(QString(), QStringLiteral("a.png"))};
    CHECK_FALSE(validateList(vecNoName, &strErr));
    CHECK(strErr.contains(QStringLiteral("名字")));

    // 名字重复
    QVector<TemplateItem> vecDup{mk(QStringLiteral("甲"), QStringLiteral("a.png")),
                                 mk(QStringLiteral("甲"), QStringLiteral("b.png"))};
    CHECK_FALSE(validateList(vecDup, &strErr));
    CHECK(strErr.contains(QStringLiteral("重复")));

    // 20260920 ZJH 保留词：HALCON 用 'all' / 'best' 选匹配结果，一份模板叫这个名字，
    // 回读标识时到底是选择器还是模板名就说不清了。大小写都要拦
    for (const char* sz : {"all", "best", "All", "BEST"}) {
        QVector<TemplateItem> vecRes{mk(QString::fromLatin1(sz), QStringLiteral("a.png"))};
        CAPTURE(sz);
        CHECK_FALSE(validateList(vecRes, &strErr));
        CHECK(strErr.contains(QStringLiteral("保留词")));
    }

    // 20260920 ZJH 两份用同一张参考图 —— 「同一张照片上框两个特征」正是多模板最常见的用法之一，
    // 所以这条一定会被现场踩到。资产按主干名落盘，撞名就是三份资产互相覆盖
    QVector<TemplateItem> vecSameRef{mk(QStringLiteral("甲"), QStringLiteral("E:/x/part.png")),
                                     mk(QStringLiteral("乙"), QStringLiteral("E:/x/part.png"))};
    CHECK_FALSE(validateList(vecSameRef, &strErr));
    INFO("同参考图的提示：" << strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("参考图")));

    // 只是扩展名不同也算撞：主干名去掉的就是扩展名
    QVector<TemplateItem> vecSameStem{mk(QStringLiteral("甲"), QStringLiteral("E:/x/part.png")),
                                      mk(QStringLiteral("乙"), QStringLiteral("E:/x/part.bmp"))};
    CHECK_FALSE(validateList(vecSameStem, &strErr));

    // 正常的两份：过
    QVector<TemplateItem> vecOk{mk(QStringLiteral("甲"), QStringLiteral("E:/x/p1.png")),
                                mk(QStringLiteral("乙"), QStringLiteral("E:/x/p2.png"))};
    CHECK(validateList(vecOk, &strErr));
    CHECK(strErr.isEmpty());
}

TEST_CASE("TemplateList 09-20: 主干名与唯一名") {
    // 主干名：两种分隔符都认；最后一个 '.' 要在最后一个分隔符之后才算扩展名
    CHECK(assetStemOfRef(QStringLiteral("E:/a/b.png")) == QStringLiteral("E:/a/b"));
    CHECK(assetStemOfRef(QStringLiteral("E:\\a\\b.png")) == QStringLiteral("E:\\a\\b"));
    // 20260920 ZJH 目录名里带点、文件名不带扩展名：整串原样返回。
    // 只找 '.' 不看分隔符的话这里会被切成 "E:/a"，之后所有资产都落到错地方
    CHECK(assetStemOfRef(QStringLiteral("E:/a.b/model")) == QStringLiteral("E:/a.b/model"));
    CHECK(assetStemOfRef(QString()).isEmpty());

    // 唯一名：第一份就叫「模板」，第二份才带数字
    QVector<TemplateItem> vec;
    CHECK(uniqueName(vec, QStringLiteral("模板")) == QStringLiteral("模板"));
    vec.push_back(mk(QStringLiteral("模板"), QStringLiteral("a.png")));
    CHECK(uniqueName(vec, QStringLiteral("模板")) == QStringLiteral("模板2"));
    vec.push_back(mk(QStringLiteral("模板2"), QStringLiteral("b.png")));
    CHECK(uniqueName(vec, QStringLiteral("模板")) == QStringLiteral("模板3"));
    // 中间那个被删掉之后，空出来的名字要能被重新用上（而不是一路往后数）
    vec.remove(0);
    CHECK(uniqueName(vec, QStringLiteral("模板")) == QStringLiteral("模板"));
}

TEST_CASE("TemplateList 09-20: 键名与算子侧的契约") {
    // 20260920 ZJH 界面这边是**第二份**解析实现（算子住在插件里，界面不链接它）。
    // 两份之间唯一的契约就是这六个键名，差一个字母就是"界面看着填了、算子读不到"。
    // 这条用例把契约钉成断言：改了任一边，这里会红
    QVector<TemplateItem> vec{mk(QStringLiteral("甲"), QStringLiteral("a.png"))};
    vec[0].strMaskFile = QStringLiteral("m.hobj");
    vec[0].strClutterFile = QStringLiteral("c.hobj");
    // 20261011 ZJH Q2c-T1：算子侧早就认每份模板自己的原点十字（ShapeMatchParams::templateList 的 origin:{row,col}），
    // 契约从六个键变成七个——界面这边以前不认它，写回清单时把它静默丢掉
    vec[0].bHasOrigin = true;
    vec[0].dOriginRow = 12.5;
    vec[0].dOriginCol = 34.0;
    const QJsonDocument doc = QJsonDocument::fromJson(serializeTemplates(vec).toUtf8());
    REQUIRE(doc.isArray());
    REQUIRE(doc.array().size() == 1);
    const QJsonObject o = doc.array().at(0).toObject();
    for (const char* sz : {"name", "on", "refImage", "modelRoi", "maskFile", "clutterFile", "origin"}) {
        CAPTURE(sz);
        CHECK(o.contains(QString::fromLatin1(sz)));
    }
    const QJsonObject g = o.value(QStringLiteral("origin")).toObject();   // 20261011 ZJH 原点两个键与算子侧逐字相同
    CHECK(g.value(QStringLiteral("row")).toDouble() == 12.5);
    CHECK(g.value(QStringLiteral("col")).toDouble() == 34.0);
    const QJsonObject r = o.value(QStringLiteral("modelRoi")).toObject();
    for (const char* sz : {"r1", "c1", "r2", "c2"}) {
        CAPTURE(sz);
        CHECK(r.contains(QString::fromLatin1(sz)));
    }
    // 参数键本身
    CHECK(keyTemplates() == QStringLiteral("templates"));
}

// 20260920 ZJH 清单的两条**决策**（mirrorFlatInto / addTemplate）。
// 它们原先写在 NodeSetupWindow 里，于是只能靠起一个 GUI 进程才验得了——本项目的测试进程是
// QCoreApplication，构造任何 QWidget 会当场 abort（第一版控件级用例就是这么崩的）。
// 下沉到纯逻辑层之后，这两条真正会出事的规则才钉得住。
TEST_CASE("TemplateList 09-20: 镜像只覆盖编辑缓冲那四个字段，越界原样返回") {
    QVector<TemplateItem> vec{mk(QStringLiteral("甲"), QStringLiteral("a/1.png"), 1, 2, 3, 4),
                              mk(QStringLiteral("乙"), QStringLiteral("a/2.png"), 50, 60, 70, 80)};
    vec[1].bOn = false;

    TemplateItem flat = mk(QString(), QStringLiteral("a/new.png"), 9, 9, 99, 99);
    flat.strMaskFile = QStringLiteral("m.hobj");

    const QVector<TemplateItem> vecOut = mirrorFlatInto(vec, 1, flat);
    REQUIRE(vecOut.size() == 2);
    // 第 0 份一个字都不能动
    CHECK(vecOut[0].strRefImage == QStringLiteral("a/1.png"));
    CHECK(vecOut[0].roiModel.value(QStringLiteral("r1")).toDouble() == doctest::Approx(1));
    // 第 1 份的四个编辑字段换成平键的内容
    CHECK(vecOut[1].strRefImage == QStringLiteral("a/new.png"));
    CHECK(vecOut[1].roiModel.value(QStringLiteral("c2")).toDouble() == doctest::Approx(99));
    CHECK(vecOut[1].strMaskFile == QStringLiteral("m.hobj"));
    // 20260920 ZJH 要害：**名字与勾选状态归清单自己管**，不能被平键冲掉。
    // flat 的名字是空串、bOn 是缺省 true——抄过来的话，一次刷新就会把「乙」改没、把停用改成启用
    CHECK(vecOut[1].strName == QStringLiteral("乙"));
    CHECK_FALSE(vecOut[1].bOn);

    // 越界与空表：原样返回，不报错不崩。调用方每次刷新都会走这条路，
    // 而清单随时可能刚被删短——越界在这里是常态而不是异常
    CHECK(mirrorFlatInto(vec, 5, flat).size() == 2);
    CHECK(mirrorFlatInto(vec, 5, flat)[1].strRefImage == QStringLiteral("a/2.png"));
    CHECK(mirrorFlatInto(vec, -1, flat)[0].strRefImage == QStringLiteral("a/1.png"));
    CHECK(mirrorFlatInto({}, 0, flat).isEmpty());
}

TEST_CASE("TemplateList 09-20: 「新增」先收编现有那一份，新的一份不带参考图") {
    const QVariantMap roiDef{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0},
                             {QStringLiteral("r2"), 100.0}, {QStringLiteral("c2"), 100.0}};

    // ① 单模板节点（清单为空）点「新增」：必须变成**两份**。
    // 只有一份就说明原来那份被丢了——多模板模式下算子只读清单，用户的感受是
    //「我点了新增，原来的模板没了」
    TemplateItem flat = mk(QString(), QStringLiteral("assets/工位1/形匹.ref.png"), 11, 22, 33, 44);
    flat.strMaskFile = QStringLiteral("assets/工位1/形匹.mask.hobj");
    const QVector<TemplateItem> vec1 = addTemplate({}, flat, roiDef);
    REQUIRE(vec1.size() == 2);
    CHECK(vec1[0].strRefImage == QStringLiteral("assets/工位1/形匹.ref.png"));
    CHECK(vec1[0].roiModel.value(QStringLiteral("r1")).toDouble() == doctest::Approx(11));
    CHECK(vec1[0].strMaskFile == QStringLiteral("assets/工位1/形匹.mask.hobj"));
    CHECK(vec1[0].bOn);
    CHECK_FALSE(vec1[0].strName.isEmpty());   // 收编时要补一个名字，否则整张清单过不了校验

    // ② 新的那一份**不带参考图**：抄一份现成路径过来就是两份撞同一个资产主干名
    CHECK(vec1[1].strRefImage.isEmpty());
    CHECK(vec1[1].roiModel.value(QStringLiteral("c2")).toDouble() == doctest::Approx(100));
    CHECK(vec1[1].bOn);
    // 名字不重复，且整张清单立刻就是合法的（不必等用户再去改什么）
    CHECK(vec1[0].strName != vec1[1].strName);
    QString strErr;
    CHECK_MESSAGE(validateList(vec1, &strErr), strErr.toStdString());

    // ③ 已经是多模板时再点「新增」：只追加一份，前面的原样
    const QVector<TemplateItem> vec2 = addTemplate(vec1, flat, roiDef);
    REQUIRE(vec2.size() == 3);
    CHECK(vec2[0].strName == vec1[0].strName);
    CHECK(vec2[1].strName == vec1[1].strName);
    CHECK(vec2[2].strRefImage.isEmpty());
    CHECK(validateList(vec2, &strErr));
    // 20260920 ZJH 连点三次「新增」也必须一直合法——名字靠 uniqueName 自动避让，
    // 而**参考图都为空**不算撞（空主干名不进唯一性判据），否则第二次新增就会被自己的校验拦住
    const QVector<TemplateItem> vec3 = addTemplate(vec2, flat, roiDef);
    CHECK_MESSAGE(validateList(vec3, &strErr), strErr.toStdString());
    CHECK(vec3.size() == 4);
}

// ============================================================================
// 20260925 ZJH 09-25 实测事故：打开多模板节点，平键被镜像进了错的那一份
// ============================================================================

TEST_CASE("TemplateList 09-25: 平键属于哪一份——按用户那份方案的原样数据") {
    // 用户的轮廓匹配：「模板」停用、「模板2」启用；平键是最后编辑的模板2
    QVector<TemplateItem> vec{mk(QStringLiteral("模板"), QStringLiteral("assets/工位1/轮廓匹配.ref.png"), 873.5, 2341.5, 2969.5, 4457.5),
                              mk(QStringLiteral("模板2"), QStringLiteral("assets/工位1/轮廓匹配.模板2.ref.png"), 805.5, 2333.5, 3125.5, 4477.5)};
    vec[0].bOn = false;
    const TemplateItem flat = mk(QString(), QStringLiteral("assets/工位1/轮廓匹配.模板2.ref.png"), 805.5, 2333.5, 3125.5, 4477.5);

    const int nOwner = flatOwnerIndex(vec, flat);
    CHECK(nOwner == 1);
    // 要害：按认出来的下标镜像，清单**一个字都不变**（修复前窗口下标是 0，镜像把模板2 的图和框抄进了「模板」）
    CHECK(serializeTemplates(mirrorFlatInto(vec, nOwner, flat)) == serializeTemplates(vec));
    // 反证：按 0 镜像就是事故那一下——两份参考图相同，validateList 拒收（算子侧同样拒，整个工位起不来）
    QString strErr;
    CHECK_FALSE(validateList(mirrorFlatInto(vec, 0, flat), &strErr));
}

TEST_CASE("TemplateList 09-25: 模型区在别处改过——按参考图认；整个对不上——返回 -1，不猜") {
    const QVector<TemplateItem> vec{mk(QStringLiteral("甲"), QStringLiteral("a/1.png"), 1, 2, 3, 4),
                                    mk(QStringLiteral("乙"), QStringLiteral("a/2.png"), 5, 6, 7, 8)};
    // 属性表里直接改了模型区：参考图仍能唯一认出是「乙」
    CHECK(flatOwnerIndex(vec, mk(QString(), QStringLiteral("a/2.png"), 50, 60, 70, 80)) == 1);
    // 参考图也不是任何一份的：认不出
    CHECK(flatOwnerIndex(vec, mk(QString(), QStringLiteral("a/9.png"), 1, 2, 3, 4)) == -1);
    // 空参考图不按参考图认（「新增」出来的几份都可以是空的）
    CHECK(flatOwnerIndex(vec, mk(QString(), QString(), 9, 9, 9, 9)) == -1);
    CHECK(flatOwnerIndex({}, mk(QString(), QStringLiteral("a/1.png"))) == -1);
}

TEST_CASE("TemplateList 09-25: 模型区按数值比——805 与 805.0 是同一个框") {
    TemplateItem a = mk(QStringLiteral("甲"), QStringLiteral("a/1.png"));
    a.roiModel = QVariantMap{{QStringLiteral("r1"), 805}, {QStringLiteral("c1"), 20}, {QStringLiteral("r2"), 30}, {QStringLiteral("c2"), 40}};
    TemplateItem flat = mk(QString(), QStringLiteral("a/1.png"));
    flat.roiModel = QVariantMap{{QStringLiteral("r1"), 805.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 30.0}, {QStringLiteral("c2"), 40.0}};
    TemplateItem other = mk(QStringLiteral("乙"), QStringLiteral("a/2.png"));
    // 放在第二位：若按类型比判成不等，第一轮全等认不出、第二轮按参考图认出的也是它——
    // 所以另造一份同参考图不同框的在前面，确保这条用例真的在考第一轮
    CHECK(flatOwnerIndex({other, a}, flat) == 1);
    TemplateItem sameRefDiffRoi = a;
    sameRefDiffRoi.strName = QStringLiteral("丙");
    sameRefDiffRoi.roiModel.insert(QStringLiteral("r1"), 1.0);
    CHECK(flatOwnerIndex({sameRefDiffRoi, a}, flat) == 1);   // 全等的那一份优先于只有参考图相同的那一份
}

// ============================================================================
// 20260930 ZJH 主界面就地改模板（用户 09-30「点训练有弹出面板了，不用弹出了，后面都用这种模式」）
// 主界面不开窗口就训练 / 改掩模 / 框模型区；多模板时要先认出改的是哪一份、改完镜像回清单
// ============================================================================

TEST_CASE("TemplateList 09-30: 主界面改模板前先认目标——单模板 / 认得出 / 认不出 / 清单坏了") {
    // 单模板（templates 空串）：平键就是算子读的那份，直接改、不镜像
    const InlineTemplateTarget single = inlineTemplateTarget(QString(), mk(QString(), QStringLiteral("a/1.png")));
    CHECK_FALSE(single.bMulti);
    CHECK(single.nIndex == -1);
    CHECK(single.strName.isEmpty());
    CHECK(single.strWhyNot.isEmpty());
    // 只有空白也算单模板（与 parseTemplates 同口径）
    CHECK_FALSE(inlineTemplateTarget(QStringLiteral("  "), mk(QString(), QString())).bMulti);

    const QVector<TemplateItem> vec{mk(QStringLiteral("模板"), QStringLiteral("assets/工位1/轮廓匹配.ref.png"), 1, 2, 3, 4),
                                    mk(QStringLiteral("模板2"), QStringLiteral("assets/工位1/轮廓匹配.模板2.ref.png"), 5, 6, 7, 8)};
    const QString strJson = serializeTemplates(vec);   // 多模板清单原文

    // 平键就是第二份：认出下标与名字（名字要拿去给参考图 / 掩模文件起名）
    const InlineTemplateTarget hit = inlineTemplateTarget(strJson, mk(QString(), QStringLiteral("assets/工位1/轮廓匹配.模板2.ref.png"), 5, 6, 7, 8));
    CHECK(hit.bMulti);
    CHECK(hit.nIndex == 1);
    CHECK(hit.strName == QStringLiteral("模板2"));
    CHECK(hit.strWhyNot.isEmpty());

    // 模型区在属性表里改过：按参考图仍认得出
    const InlineTemplateTarget byRef = inlineTemplateTarget(strJson, mk(QString(), QStringLiteral("assets/工位1/轮廓匹配.ref.png"), 90, 90, 99, 99));
    CHECK(byRef.nIndex == 0);
    CHECK(byRef.strName == QStringLiteral("模板"));
    CHECK(byRef.strWhyNot.isEmpty());

    // 认不出：不猜，给原因（猜错就把这份的改动写进别的模板）
    const InlineTemplateTarget miss = inlineTemplateTarget(strJson, mk(QString(), QStringLiteral("a/9.png"), 1, 2, 3, 4));
    CHECK(miss.bMulti);
    CHECK(miss.nIndex == -1);
    CHECK_FALSE(miss.strWhyNot.isEmpty());

    // 清单是坏 JSON：**不能**当成单模板（那样会往平键里写、算子却拒收整个清单），同样给原因
    const InlineTemplateTarget bad = inlineTemplateTarget(QStringLiteral("[{\"name\":"), mk(QString(), QStringLiteral("a/1.png")));
    CHECK(bad.bMulti);
    CHECK(bad.nIndex == -1);
    CHECK_FALSE(bad.strWhyNot.isEmpty());
}

TEST_CASE("TemplateList 09-30: 主界面改完镜像回清单——只改那一份，没变不写") {
    QVector<TemplateItem> vec{mk(QStringLiteral("模板"), QStringLiteral("a/1.png"), 1, 2, 3, 4),
                              mk(QStringLiteral("模板2"), QStringLiteral("a/2.png"), 5, 6, 7, 8)};
    vec[0].bOn = false;                                // 第一份停用：镜像不能把勾选改掉
    const QString strJson = serializeTemplates(vec);   // 清单原文

    // 训练换了参考图、框了新模型区、画了掩模：只落到第二份，名字与勾选不动
    TemplateItem flat = mk(QString(), QStringLiteral("a/2.新.png"), 50, 60, 70, 80);
    flat.strMaskFile = QStringLiteral("a/形状匹配.模板2.mask.hobj");
    QString strNew;   // 镜像后的新原文
    REQUIRE(mirrorFlatJson(strJson, 1, flat, &strNew));
    const QVector<TemplateItem> vecNew = parseTemplates(strNew);
    REQUIRE(vecNew.size() == 2);
    CHECK(serializeTemplates({vecNew[0]}) == serializeTemplates({vec[0]}));   // 第一份逐字不变（含停用）
    CHECK(vecNew[1].strName == QStringLiteral("模板2"));
    CHECK(vecNew[1].bOn);
    CHECK(vecNew[1].strRefImage == QStringLiteral("a/2.新.png"));
    CHECK(vecNew[1].roiModel.value(QStringLiteral("r1")).toDouble() == 50);
    CHECK(vecNew[1].strMaskFile == QStringLiteral("a/形状匹配.模板2.mask.hobj"));

    // 平键与那一份一样：没变，不写（否则每次都置脏、触发一次重训判定）
    QString strSame = QStringLiteral("未动");
    CHECK_FALSE(mirrorFlatJson(strJson, 1, mk(QString(), QStringLiteral("a/2.png"), 5, 6, 7, 8), &strSame));
    // 手敲的 JSON（键序、空白与本层写法不同）内容相同也算没变
    const QString strHand = QStringLiteral(
        "[ {\"on\": false, \"name\": \"模板\", \"refImage\": \"a/1.png\", \"modelRoi\": {\"c1\": 2, \"r1\": 1, \"c2\": 4, \"r2\": 3}},\n"
        "  {\"name\": \"模板2\", \"refImage\": \"a/2.png\", \"modelRoi\": {\"r1\": 5, \"c1\": 6, \"r2\": 7, \"c2\": 8}} ]");
    CHECK_FALSE(mirrorFlatJson(strHand, 1, mk(QString(), QStringLiteral("a/2.png"), 5, 6, 7, 8), &strSame));
    // 手敲的 JSON 真有改动时照样写出规范化的新串
    CHECK(mirrorFlatJson(strHand, 1, flat, &strNew));

    // 下标越界 / 原文坏了 / 单模板：不写
    CHECK_FALSE(mirrorFlatJson(strJson, 2, flat, &strNew));
    CHECK_FALSE(mirrorFlatJson(strJson, -1, flat, &strNew));
    CHECK_FALSE(mirrorFlatJson(QStringLiteral("[{"), 0, flat, &strNew));
    CHECK_FALSE(mirrorFlatJson(QString(), 0, flat, &strNew));   // 单模板没有清单可镜像
}

TEST_CASE("TemplateList Q2c-T1: 每份模板的原点往返逐字稳定，镜像与新增都不丢原点") {
    // 20261011 ZJH 模板制作页「原点单击设」写的就是这一份的 origin；界面解析丢了它，写回清单时原点被静默抹掉、模型整体平移
    QVector<TemplateItem> vec{mk(QStringLiteral("模板"), QStringLiteral("a/1.png")), mk(QStringLiteral("模板2"), QStringLiteral("a/2.png"))};
    vec[1].bHasOrigin = true;
    vec[1].dOriginRow = 0.0;   // 20261011 ZJH (0,0) 是合法的十字位置（参考图左上角），不能当「没设」
    vec[1].dOriginCol = 0.0;
    const QString strOnce = serializeTemplates(vec);
    QString strErr;
    const QVector<TemplateItem> vecBack = parseTemplates(strOnce, &strErr);
    CHECK(strErr.isEmpty());
    REQUIRE(vecBack.size() == 2);
    CHECK_FALSE(vecBack[0].bHasOrigin);                      // 20261011 ZJH 没设的不凭空长出来
    CHECK(vecBack[1].bHasOrigin);                            // 20261011 ZJH (0,0) 也认作设过
    CHECK(serializeTemplates(vecBack) == strOnce);           // 20261011 ZJH 往返逐字相同
    CHECK_FALSE(strOnce.left(strOnce.indexOf(QStringLiteral("模板2"))).contains(QStringLiteral("origin")));   // 20261011 ZJH 第一份没写 origin 键
    // 20261011 ZJH 镜像只动编辑缓冲那四个字段：原点归这一份自己，平键冲不掉它
    const TemplateItem flat = mk(QString(), QStringLiteral("a/2.新.png"), 9, 9, 99, 99);
    const QVector<TemplateItem> vecMirror = mirrorFlatInto(vecBack, 1, flat);
    REQUIRE(vecMirror.size() == 2);
    CHECK(vecMirror[1].bHasOrigin);
    QString strNew;
    REQUIRE(mirrorFlatJson(strOnce, 1, flat, &strNew));
    const QVector<TemplateItem> vecNew = parseTemplates(strNew);
    REQUIRE(vecNew.size() == 2);
    CHECK(vecNew[1].bHasOrigin);
    CHECK(vecNew[1].strRefImage == QStringLiteral("a/2.新.png"));
    // 20261011 ZJH 新增一份：原有各份的原点原样保留，新的一份不带原点
    const QVector<TemplateItem> vecAdd = addTemplate(vecBack, flat, QVariantMap{});
    REQUIRE(vecAdd.size() == 3);
    CHECK(vecAdd[1].bHasOrigin);
    CHECK_FALSE(vecAdd[2].bHasOrigin);
}

