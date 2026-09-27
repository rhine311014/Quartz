// 20260909 ZJH U1-d Task 7（终审 m4 落地）：把 `LocalRunHint` 的三个函数钉进回归网。
//
// 为什么值得测：这三段是**编辑器与节点设置窗口共用**的同一句话（Task 5 把它们从 FlowEditController.cpp 的匿名
// 命名空间搬到 07适配层就是为了不让两个窗口的措辞分叉）。其中最要紧的一条是 Ruling 6 定下的措辞分野——
// 「运行到此」截断了流程、判定节点很可能压根没跑到，此时 DisplayPack::bOk 会退化成"合格"，拿它写 OK 是
// 对用户撒谎。这条分野只存在于一个 if 里，没有任何编译期约束拦着后来的人把它改回去，所以要用例守住。
//
// 能这么测的前提：`LocalRunHint` 只依赖 QtCore + vision（LocalRunResult / RunReport / NodeBrief），一行部件
// 代码都没有，本测试进程只有 QCoreApplication（见 TestMain.cpp）也能构造入参、直接调函数。
#include <doctest/doctest.h>

#include "LocalRunHint.h"

#include <QVector>

using namespace quartz;
using namespace quartz::ui;

namespace {

// 20260909 ZJH 造一条节点摘要：名字 + 状态 + 自判 bOk。nUs 不参与本文件任何一条判据（提示里的耗时取的是
// LocalRunResult::nTotalUs，不是逐节点耗时），故不设
// 20260914 ZJH M0-T2（缺口存档 U-07）：多一个 strError 参数。原来「原因」不在摘要里、要另造一份
// vision::NodeReport 按名字联表去取；U-07 给 NodeBrief 补上 strError（buildDisplayPack 逐节点原样抄一次）
// 之后，原因与节点摘要同处一地，用例也就不必再维护两张要按名字对齐的表
vision::NodeBrief brief(const QString& strNode, abi::ToolStatus status, bool bOk, const QString& strError = QString()) {
    vision::NodeBrief b;                 // 值类型，逐字段填
    b.strNode  = strNode;                // 节点名：提示里「第一个异常节点」报的就是它
    b.status   = status;                 // 引擎状态：Ok / Failed / ConfigError…
    b.bOk      = bOk;                    // 自判：status 为 Ok 时仍可能判 NG（判定节点）
    b.strError = strError;               // 算子自己写的人话原因；留空则 firstAbnormalText 退回状态名
    return b;                            // 返回填好的摘要
}

// 20260909 ZJH 造一次「本地运行成功」的结果：只填提示函数真正会读的两样东西——耗时与显示包的 bOk。
// 参数 bDisplayOk 决定整条试跑那一路写 OK 还是 NG（localRunHint 读的是 view.pDisplay->bOk）
// 20260914 ZJH M0-T2（U-07）：`report.nodes` 不再填。提示函数已经不读 RunReport 了，而**故意留它空着**
// 正是本文件最要紧的一条回归——产线路径上界面手里根本没有 RunReport，只有 DisplayPack；报告空着还能报出
// 原因，就证明这句话不再依赖那份只有本地试跑才有的数据
LocalRunResult result(qint64 nTotalUs, bool bDisplayOk) {
    LocalRunResult res;                                    // 值类型，逐字段填
    res.bOk       = true;                                  // 执行本身成功（失败那一路走的是 strError，不到提示函数这里）
    res.nTotalUs  = nTotalUs;                              // 提示里那个「X ms」的唯一来源
    auto pPack     = std::make_shared<vision::DisplayPack>();   // 显示包：整条试跑那一路只读它的 bOk
    pPack->bOk     = bDisplayOk;                           // 工位判定口径（三道闸门的结论）
    res.view.pDisplay = pPack;                             // 转成 shared_ptr<const DisplayPack> 存进记录视图
    return res;                                            // 返回组装好的结果
}

}   // namespace

TEST_CASE("LocalRunHint: 整条试跑写 OK/NG、运行到此只报事实、异常节点只列第一个、冻结尾句已随按钮删除") {

    SUBCASE("isNodeAbnormal：status 非 Ok，或 status Ok 但自判 NG，都算异常") {
        // 判据必须与 NodeItem::setBrief 的配色逐条对齐——提示区的「M 个节点异常」要和画布上「M 张卡片不绿」同数
        CHECK_FALSE(isNodeAbnormal(brief(QStringLiteral("A"), abi::ToolStatus::Ok, true)));      // 跑通且合格 = 绿
        CHECK(isNodeAbnormal(brief(QStringLiteral("A"), abi::ToolStatus::Ok, false)));           // 跑通但判 NG = 不绿
        CHECK(isNodeAbnormal(brief(QStringLiteral("A"), abi::ToolStatus::Failed, true)));        // 故障（哪怕 bOk 为真）= 不绿
        CHECK(isNodeAbnormal(brief(QStringLiteral("A"), abi::ToolStatus::ConfigError, false)));  // 配置错 = 不绿
        // 20260925 ZJH A6：Skipped（停用 / 单跑时沿用上轮的上游）是中性描边，不是坏了
        CHECK_FALSE(isNodeAbnormal(brief(QStringLiteral("A"), abi::ToolStatus::Skipped, true)));
        // 20260928 ZJH ④ 复查 R1：跳过却被引擎判了不合格（J3 / J1）是本件 NG 的原因，与画布红卡片同数；
        // 单跑时「沿用上次」的上游 ok 是上一轮的残留，不算
        vision::NodeBrief bJ3 = brief(QStringLiteral("判"), abi::ToolStatus::Skipped, false);
        bJ3.skipReason = vision::SkipReason::Branch;
        CHECK(isNodeAbnormal(bJ3));
        bJ3.skipReason = vision::SkipReason::Disabled;
        CHECK(isNodeAbnormal(bJ3));
        bJ3.skipReason = vision::SkipReason::OnlyOther;
        CHECK_FALSE(isNodeAbnormal(bJ3));
    }

    SUBCASE("A6 自动单跑：上游 Skipped 不算异常、不算节点数——原先写「有 1 个节点异常（图像源：Skipped）」") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Skipped, true),
            brief(QStringLiteral("卡尺"), abi::ToolStatus::Ok, true),
        };
        const LocalRunResult res = result(12400, true);
        const QString strHint = localRunHint(res, QStringLiteral("卡尺"), vecNodes);
        CHECK(strHint == QStringLiteral("已跑到「卡尺」：1 个节点，全部正常，12.4 ms"));
        CHECK_FALSE(strHint.contains(QStringLiteral("异常")));
    }

    SUBCASE("整条试跑（strLocalNode 空）：全绿写 OK，带节点数与耗时") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("形状匹配"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("判定"), abi::ToolStatus::Ok, true),
        };
        const LocalRunResult res = result(10500, true);   // 10500 us → 「10.5 ms」
        CHECK(localRunHint(res, QString(), vecNodes)
              == QStringLiteral("试跑完成：OK，3 个节点，10.5 ms"));
    }

    SUBCASE("整条试跑：判定 NG 时写 NG，并在括号里补第一个异常节点的「名字：原因」") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("找圆"), abi::ToolStatus::Ok, false),      // 跑通但判 NG，算子没写 strErr
            brief(QStringLiteral("判定"), abi::ToolStatus::Ok, false),
        };
        const LocalRunResult res = result(8000, false);   // pDisplay->bOk 为假 = 工位判定口径不合格
        // 算子没留错误文本且 status 为 Ok → 退回「判定不通过」这句人话（不是英文状态名 "Ok"）
        CHECK(localRunHint(res, QString(), vecNodes)
              == QStringLiteral("试跑完成：NG，3 个节点，8.0 ms（找圆：判定不通过）"));
    }

    SUBCASE("整条试跑：算子写了 strErr 时优先用它，不用状态名") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("形状匹配"), abi::ToolStatus::ConfigError, false, QStringLiteral("未训练：请填 refImage")),
        };
        const LocalRunResult res = result(1234, false);
        CHECK(localRunHint(res, QString(), vecNodes)
              == QStringLiteral("试跑完成：NG，2 个节点，1.2 ms（形状匹配：未训练：请填 refImage）"));
    }

    SUBCASE("整条试跑：非 Ok 状态且算子没写 strErr → 退回英文状态名") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("卡尺"), abi::ToolStatus::Failed, false),
        };
        const LocalRunResult res = result(500, false);
        CHECK(localRunHint(res, QString(), vecNodes)
              == QStringLiteral("试跑完成：NG，1 个节点，0.5 ms（卡尺：Failed）"));
    }

    SUBCASE("运行到此（strLocalNode 非空）：一律不写 OK/NG，只报跑到哪、几个节点、正常与否") {
        // 20260909 ZJH 这是 Ruling 6 的核心：pDisplay->bOk 在截断场景下会退化成"合格"（三道闸门里
        // 「有判定节点就看它」那条因为判定压根没跑到、列表为空而恒真）。故意把 bDisplayOk 造成 true，
        // 断言输出里**一个 OK 字样都没有**——写了就是对用户撒谎"这条流程判合格了"
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("形状匹配"), abi::ToolStatus::Ok, true),
        };
        const LocalRunResult res = result(3300, true);
        const QString strHint = localRunHint(res, QStringLiteral("形状匹配"), vecNodes);
        CHECK(strHint == QStringLiteral("已跑到「形状匹配」：2 个节点，全部正常，3.3 ms"));
        CHECK_FALSE(strHint.contains(QStringLiteral("OK")));   // 不许出现工位判定口径的字样
        CHECK_FALSE(strHint.contains(QStringLiteral("NG")));
    }

    SUBCASE("运行到此：有异常节点时报个数，并在括号里补第一个") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("形状匹配"), abi::ToolStatus::ConfigError, false, QStringLiteral("模型未训练")),
        };
        const LocalRunResult res = result(2000, false);
        const QString strHint = localRunHint(res, QStringLiteral("形状匹配"), vecNodes);
        CHECK(strHint == QStringLiteral("已跑到「形状匹配」：2 个节点，有 1 个节点异常，2.0 ms（形状匹配：模型未训练）"));
        CHECK_FALSE(strHint.contains(QStringLiteral("NG")));   // 截断路径连 NG 也不写，只报事实
    }

    SUBCASE("异常节点只列第一个（顶栏提示区是单行 QLabel，两条会挤到看不清）") {
        // 三个异常节点，提示里只出现最靠前那个的名字与原因，另外两个的原因一个字都不出现
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
            brief(QStringLiteral("形状匹配"), abi::ToolStatus::Failed, false, QStringLiteral("第一条原因")),
            brief(QStringLiteral("找圆"), abi::ToolStatus::Failed, false, QStringLiteral("第二条原因")),
            brief(QStringLiteral("卡尺"), abi::ToolStatus::Failed, false, QStringLiteral("第三条原因")),
        };
        const LocalRunResult res = result(9000, false);
        const QString strHint = localRunHint(res, QString(), vecNodes);
        CHECK(strHint == QStringLiteral("试跑完成：NG，4 个节点，9.0 ms（形状匹配：第一条原因）"));
        CHECK_FALSE(strHint.contains(QStringLiteral("第二条原因")));
        CHECK_FALSE(strHint.contains(QStringLiteral("第三条原因")));
        // 计数仍是全部异常节点数（提示区的 M 要等于画布上不绿的卡片数），只是名字只列一个
        CHECK(localRunHint(res, QStringLiteral("卡尺"), vecNodes)
              == QStringLiteral("已跑到「卡尺」：4 个节点，有 3 个节点异常，9.0 ms（形状匹配：第一条原因）"));
    }

    SUBCASE("firstAbnormalText：全绿时返回空串，提示里因而不带括号那一段") {
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("图像源"), abi::ToolStatus::Ok, true),
        };
        const LocalRunResult res = result(1000, true);
        CHECK(firstAbnormalText(vecNodes).isEmpty());
        CHECK(localRunHint(res, QString(), vecNodes) == QStringLiteral("试跑完成：OK，1 个节点，1.0 ms"));
    }

    SUBCASE("原因只来自 NodeBrief::strError，手里没有 RunReport 也照样报得出（M0-T2 / U-07）") {
        // 20260914 ZJH 这条守的是 U-07 那次重构的成果，不是文案。原实现要拿 RunReport 按节点名去捞 strErr，
        // 那份数据**只有本地试跑才有**：产线路径上界面收到的是 RecordView，里面只有 DisplayPack，没有报告。
        // 于是同一句"为什么失败"当时只能在试跑窗口说出口，运行画面永远说不出。改成读 brief.strError 之后，
        // 两条路径共用一份数据。这里把 res.report 整个留空（result() 已不再填它），断言原因照样出现——
        // 若哪天有人把联表查询加回去，这条会立刻红：空报告里找不到节点，原因会退化成英文状态名 "Failed"
        const QVector<vision::NodeBrief> vecNodes = {
            brief(QStringLiteral("找圆"), abi::ToolStatus::Failed, false, QStringLiteral("圆心落在图像外")),
        };
        const LocalRunResult res = result(1500, false);
        CHECK(res.report.nodes.isEmpty());   // 前提：这次断言确实是在"没有报告"的条件下做的
        CHECK(firstAbnormalText(vecNodes) == QStringLiteral("找圆：圆心落在图像外"));
        CHECK(localRunHint(res, QString(), vecNodes)
              == QStringLiteral("试跑完成：NG，1 个节点，1.5 ms（找圆：圆心落在图像外）"));
    }

    SUBCASE("③ P3：这一轮有通信调用时，尾句说拦下 / 发出了几条；没有时一个字都不多") {
        // 画布卡片上拦下的节点是绿色 OK，不说一句用户分不清这一轮到底发没发
        const QVector<vision::NodeBrief> vecNodes = {brief(QStringLiteral("发送"), abi::ToolStatus::Ok, true)};
        LocalRunResult res = result(2000, true);
        CHECK(localRunHint(res, QString(), vecNodes) == QStringLiteral("试跑完成：OK，1 个节点，2.0 ms"));   // 没有通信调用：原样
        TrialOutput out;   // 一条拦下的发报文
        out.kind = TrialOutput::Kind::SendBytes;
        res.outputs << out;
        CHECK(localRunHint(res, QString(), vecNodes) == QStringLiteral("试跑完成：OK，1 个节点，2.0 ms；拦下 1 条输出（未发送）"));
        CHECK(localRunHint(res, QStringLiteral("发送"), vecNodes).endsWith(QStringLiteral("；拦下 1 条输出（未发送）")));   // 运行到此同样说
    }

}
