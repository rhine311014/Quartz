// 20260925 ZJH B7：配方对比（只读）——比自己为零、规格补齐不报假差异、判定档排最前、资产按内容比（前缀不同不算、
// 同名文件内容不同要报）、未设定整节点一行、换了算子整节点一行、节点只在一边
#include <doctest/doctest.h>
#include "RecipeDiff.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QHash>

#include <algorithm>   // std::find_if

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& reg() { static ToolRegistry s; static bool b = false; if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + "/plugins/tools", s); b = true; } return s; }

// 两个节点：图像源（文件来源）+ 斑点（有判定档）
Solution makeSol() {
    Solution sol;
    StationDef st;
    st.strName = "工位1";
    FlowNode src; src.strName = "图像源"; src.strType = "ImageSource";
    src.params.set("source", "file");
    src.params.set("imageFile", "assets/工位1/样图.png");
    FlowNode blob; blob.strName = "斑点"; blob.strType = "Blob";
    blob.params.set("grayMin", 100.0);
    blob.params.set("countMax", 3.0);
    st.flow.nodes = {src, blob};
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "斑点";
    st.flow.edges = {e};
    sol.stations = {st};
    return sol;
}

// 假的资产内容表：键 = 路径，值 = 内容标识；不在表里 = 文件不在
AssetIdFn fakeIds(const QHash<QString, QString>& map) {
    return [map](const QString& strPath) { return map.value(strPath); };
}

int countKind(const RecipeDiffResult& r, RecipeDiffKind kind) {
    int n = 0;
    for (const RecipeDiffRow& row : r.rows) if (row.kind == kind) ++n;
    return n;
}
}

TEST_CASE("B7 配方对比: 比自己为零；稀疏与补齐的同一份不报差异") {
    const Solution a = makeSol();
    const RecipeDiffResult self = diffSolutions(a, a, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}}));
    CHECK(self.nDiff == 0);
    CHECK_FALSE(self.rows.isEmpty());   // 相同项也在结果里（「显示相同的参数」要用）
    // B 显式写出一个与缺省相同的键：按规格补齐后两边一样，不报「只有一边有」
    Solution b = makeSol();
    b.stations[0].flow.node("斑点")->params.set("countMin", -1e9);   // 与规格缺省相同
    CHECK(diffSolutions(a, b, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}})).nDiff == 0);
    // 5 与 5.0：同一个数
    Solution c = makeSol();
    c.stations[0].flow.node("斑点")->params.set("grayMin", 100);
    CHECK(diffSolutions(a, c, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}})).nDiff == 0);
}

TEST_CASE("B7 配方对比: 改一个判定阈值与一个现场参数，判定档排在最前") {
    const Solution a = makeSol();
    Solution b = makeSol();
    b.stations[0].flow.node("斑点")->params.set("grayMin", 120.0);   // 现场档
    b.stations[0].flow.node("斑点")->params.set("countMax", 5.0);    // 判定档
    const RecipeDiffResult r = diffSolutions(a, b, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}}));
    CHECK(r.nDiff == 2);
    CHECK(r.nDiffJudge == 1);
    // rows 里也有相同项（「显示相同的参数」要用），看的是第一条**不同**的
    const auto itFirst = std::find_if(r.rows.begin(), r.rows.end(), [](const RecipeDiffRow& row) { return row.kind != RecipeDiffKind::Same; });
    REQUIRE(itFirst != r.rows.end());
    CHECK(itFirst->strKey == QStringLiteral("countMax"));   // 判定档置顶：排在现场档的 grayMin 前面
    CHECK(itFirst->kind == RecipeDiffKind::Changed);
    CHECK(itFirst->strA == QStringLiteral("3"));
    CHECK(itFirst->strB == QStringLiteral("5"));
    CHECK_FALSE(itFirst->strLabel.isEmpty());               // 中文名来自规格
    CHECK(itFirst->nTierRank == 0);
}

TEST_CASE("B7 配方对比: 资产按内容比——前缀不同不算差异，同名文件内容不同要报") {
    const Solution a = makeSol();
    Solution b = makeSol();
    b.stations[0].flow.node("图像源")->params.set("imageFile", "assets/φ12/工位1/样图.png");   // 另存为改写的前缀
    // 两个路径内容相同：不算差异
    CHECK(diffSolutions(a, b, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}, {"assets/φ12/工位1/样图.png", "h1"}})).nDiff == 0);
    // 内容不同（B 那份被重训过）：报一行，文件名一样，要注明「内容不同」
    const RecipeDiffResult r = diffSolutions(a, b, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}, {"assets/φ12/工位1/样图.png", "h2"}}));
    REQUIRE(r.nDiff == 1);
    const auto it = std::find_if(r.rows.begin(), r.rows.end(), [](const RecipeDiffRow& row) { return row.kind == RecipeDiffKind::Changed; });
    REQUIRE(it != r.rows.end());
    CHECK(it->strKey == QStringLiteral("imageFile"));
    CHECK(it->strA.contains(QStringLiteral("样图.png")));
    CHECK(it->strA.contains(QStringLiteral("内容不同")));
    // 两边文件都不在、文件名相同：比不了内容，不当差异
    CHECK(diffSolutions(a, b, reg(), fakeIds({})).nDiff == 0);
}

TEST_CASE("B7 配方对比: 未设定、换了算子、节点只在一边，都是整节点一行") {
    const Solution a = makeSol();
    // 未设定：B 那份没设过斑点（合成时按缺省补、打了 recipeUnset）——不逐键比
    Solution unset = makeSol();
    unset.stations[0].flow.node("斑点")->extra.insert(QStringLiteral("recipeUnset"), true);
    unset.stations[0].flow.node("斑点")->params = abi::ParamSet();   // 值是缺省，与 A 不同也不该逐键报
    const RecipeDiffResult r1 = diffSolutions(a, unset, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}}));
    CHECK(countKind(r1, RecipeDiffKind::NodeUnsetB) == 1);
    CHECK(r1.nDiff == 1);
    // 换了算子
    Solution retyped = makeSol();
    retyped.stations[0].flow.node("斑点")->strType = "Preprocess";
    const RecipeDiffResult r2 = diffSolutions(a, retyped, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}}));
    CHECK(countKind(r2, RecipeDiffKind::NodeTypeDiffers) == 1);
    CHECK(r2.nDiff == 1);
    REQUIRE_FALSE(r2.rows.isEmpty());
    CHECK(r2.rows[0].kind == RecipeDiffKind::NodeTypeDiffers);   // 整节点的差异排最前
    // 节点只在 A
    Solution fewer = makeSol();
    fewer.stations[0].flow.nodes.removeLast();
    fewer.stations[0].flow.edges.clear();
    const RecipeDiffResult r3 = diffSolutions(a, fewer, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}}));
    CHECK(countKind(r3, RecipeDiffKind::NodeOnlyA) == 1);
    CHECK(r3.nDiff == 1);
    // 启用状态不同（老格式整份方案各自一份流程）
    Solution disabled = makeSol();
    disabled.stations[0].flow.node("斑点")->bEnabled = false;
    const RecipeDiffResult r4 = diffSolutions(a, disabled, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}}));
    CHECK(r4.nDiff == 1);
}

// 20260925 ZJH P3 复查 R8：「显示一样却不相等」的兜底要说对差在哪——原先 ROI（字典）走 toDouble 两边都写「0」，
// 模板清单里改的是启用 / ROI 这种非文件字段却标成「文件内容不同」，把人引去查参考图
TEST_CASE("P3 复查 R8: 显示一样的差异——ROI 写出差的那个键，清单分清是文件还是字段") {
    Solution b = makeSol();
    Solution a2 = makeSol();
    a2.stations[0].flow.node("斑点")->params.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0000001}, {"c2", 50.0}});
    b.stations[0].flow.node("斑点")->params.set("roiRect1", QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0000002}, {"c2", 50.0}});
    const AssetIdFn ids = fakeIds({{"assets/工位1/样图.png", "h1"}, {"assets/x.png", "h1"}, {"assets/y.png", "h2"}});
    const RecipeDiffResult r = diffSolutions(a2, b, reg(), ids);
    REQUIRE(r.nDiff == 1);
    const auto it = std::find_if(r.rows.begin(), r.rows.end(), [](const RecipeDiffRow& row) { return row.kind != RecipeDiffKind::Same; });
    REQUIRE(it != r.rows.end());
    CHECK(it->strKey == QStringLiteral("roiRect1"));
    CHECK(it->strA != it->strB);                                  // 修复前两边都是「0」
    CHECK(it->strA.contains(QStringLiteral("r2=")));
    CHECK_FALSE(it->strA.contains(QStringLiteral("c1=")));        // 只写差的那个键

    // 清单：只有启用字段不同 →「清单内容不同」；只有文件内容不同 →「文件内容不同」
    Solution l1 = makeSol(), l2 = makeSol(), l3 = makeSol();
    l1.stations[0].flow.node("图像源")->params.set("imageFile", QStringLiteral("[{\"name\":\"A\",\"on\":true,\"refImage\":\"assets/x.png\"}]"));
    l2.stations[0].flow.node("图像源")->params.set("imageFile", QStringLiteral("[{\"name\":\"A\",\"on\":false,\"refImage\":\"assets/x.png\"}]"));
    l3.stations[0].flow.node("图像源")->params.set("imageFile", QStringLiteral("[{\"name\":\"A\",\"on\":true,\"refImage\":\"assets/y.png\"}]"));
    auto firstDiff = [](const RecipeDiffResult& res) {
        const auto itD = std::find_if(res.rows.begin(), res.rows.end(), [](const RecipeDiffRow& row) { return row.kind != RecipeDiffKind::Same; });
        return itD == res.rows.end() ? RecipeDiffRow{} : *itD;
    };
    const RecipeDiffRow rowField = firstDiff(diffSolutions(l1, l2, reg(), ids));
    CHECK(rowField.strA.contains(QStringLiteral("清单内容不同")));
    CHECK_FALSE(rowField.strA.contains(QStringLiteral("文件内容不同")));
    const RecipeDiffRow rowFile = firstDiff(diffSolutions(l1, l3, reg(), ids));
    CHECK(rowFile.strA.contains(QStringLiteral("文件内容不同")));
}

// 20260926 ZJH B7 后半：对比行带「能不能推」——文件类不推；判定档能推但缺省不勾；现场档缺省勾；值与类型带上
TEST_CASE("B7 推参数: 对比行的可推标记") {
    const Solution a = makeSol();
    Solution b = makeSol();
    b.stations[0].flow.node("斑点")->params.set("grayMin", 120.0);
    b.stations[0].flow.node("斑点")->params.set("countMax", 5.0);
    b.stations[0].flow.node("图像源")->params.set("imageFile", "assets/other.png");
    const RecipeDiffResult r = diffSolutions(a, b, reg(), fakeIds({{"assets/工位1/样图.png", "h1"}, {"assets/other.png", "h2"}}));
    auto rowOf = [&](const QString& strKey) {
        for (const RecipeDiffRow& row : r.rows) if (row.strKey == strKey) return row;
        return RecipeDiffRow{};
    };
    const RecipeDiffRow gray = rowOf(QStringLiteral("grayMin"));
    CHECK(gray.bPushable);
    CHECK(gray.bPushDefault);
    CHECK(gray.strType == QStringLiteral("Blob"));
    CHECK(gray.varA.toDouble() == doctest::Approx(100.0));   // 推的是 A 的值
    const RecipeDiffRow judge = rowOf(QStringLiteral("countMax"));
    CHECK(judge.bPushable);
    CHECK_FALSE(judge.bPushDefault);                          // 判定档：能推，缺省不勾
    const RecipeDiffRow file = rowOf(QStringLiteral("imageFile"));
    CHECK_FALSE(file.bPushable);                              // 文件类不推
    CHECK(countKind(r, RecipeDiffKind::Changed) == 3);
}

// 20260926 ZJH D1-R3：画布「粘贴参数」到已应用节点直写方案——文件类不搬；节点引用不写，且剪贴内容的引用必须与目标此刻的有效
// 引用相同（不同就列出来，调用方整次不粘）；其余照搬。剪贴内容里没有的键不碰
TEST_CASE("D1-R3: planParamTransplant——引用相同只搬数值；引用不同列出来；文件类不搬") {
    quartz::abi::ParamSet clip;
    clip.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    clip.set(QStringLiteral("threshold"), 35.0);
    quartz::abi::ParamSet targetSame;
    targetSame.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    const ParamTransplant cal = planParamTransplant(QStringLiteral("Caliper"), reg().paramSpecs(QStringLiteral("Caliper")), clip, targetSame);
    CHECK(cal.lstRefMismatch.isEmpty());
    CHECK_FALSE(cal.params.contains(QStringLiteral("imageFrom")));   // 引用不写（相同也不写）
    CHECK(cal.params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(35.0));
    CHECK(cal.params.keys().size() == 1);   // 剪贴内容里没有的键不补
    quartz::abi::ParamSet targetOther;
    targetOther.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    const ParamTransplant cal2 = planParamTransplant(QStringLiteral("Caliper"), reg().paramSpecs(QStringLiteral("Caliper")), clip, targetOther);
    CHECK(cal2.lstRefMismatch == QStringList{QStringLiteral("输入图键")});
    quartz::abi::ParamSet clipJudge;
    clipJudge.set(QStringLiteral("useNodes"), QStringLiteral("卡尺;新卡尺"));
    quartz::abi::ParamSet targetJudge;
    targetJudge.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    const ParamTransplant jud = planParamTransplant(QStringLiteral("Judge"), reg().paramSpecs(QStringLiteral("Judge")), clipJudge, targetJudge);
    CHECK(jud.lstRefMismatch == QStringList{QStringLiteral("参与节点")});
    CHECK(jud.params.keys().isEmpty());
    // 20260927 ZJH D1-R4：稀疏配方——没写的引用按规格缺省（卡尺缺省读 图像源.image）比，两个方向都对
    quartz::abi::ParamSet clipSparse;
    clipSparse.set(QStringLiteral("threshold"), 35.0);   // 没写 imageFrom：实际读 图像源.image
    const ParamTransplant cal3 = planParamTransplant(QStringLiteral("Caliper"), reg().paramSpecs(QStringLiteral("Caliper")), clipSparse, targetSame);
    CHECK(cal3.lstRefMismatch == QStringList{QStringLiteral("输入图键")});   // 原先漏拒：目标读的是 预处理.image
    quartz::abi::ParamSet clipExplicit;
    clipExplicit.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    clipExplicit.set(QStringLiteral("threshold"), 35.0);
    const ParamTransplant cal4 = planParamTransplant(QStringLiteral("Caliper"), reg().paramSpecs(QStringLiteral("Caliper")), clipExplicit, quartz::abi::ParamSet());
    CHECK(cal4.lstRefMismatch.isEmpty());   // 原先误拒：目标没写 imageFrom，同样读 图像源.image
    CHECK(cal4.params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(35.0));
    // 20260927 ZJH D1-R4：引用按格式归一后比——只抹写法差异（空白、分配表键顺序与缩进），读谁不同照样拒
    quartz::abi::ParamSet clipMulti;
    clipMulti.set(QStringLiteral("imageFrom"), QStringLiteral("相机A.image, 相机B.image"));
    quartz::abi::ParamSet targetMulti;
    targetMulti.set(QStringLiteral("imageFrom"), QStringLiteral("相机A.image,相机B.image"));
    CHECK(planParamTransplant(QStringLiteral("Caliper"), reg().paramSpecs(QStringLiteral("Caliper")), clipMulti, targetMulti).lstRefMismatch.isEmpty());
    quartz::abi::ParamSet targetSwap;
    targetSwap.set(QStringLiteral("imageFrom"), QStringLiteral("相机B.image,相机A.image"));   // 顺序就是通道顺序：不同
    CHECK(planParamTransplant(QStringLiteral("Caliper"), reg().paramSpecs(QStringLiteral("Caliper")), clipMulti, targetSwap).lstRefMismatch
          == QStringList{QStringLiteral("输入图键")});
    quartz::abi::ParamSet clipPlc;
    clipPlc.set(QStringLiteral("rows"), QStringLiteral("[ {\"scale\": 100, \"key\" : \"找圆.diameter\"} ]"));   // 用户手写：有空白、键在后
    quartz::abi::ParamSet targetPlc;
    targetPlc.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"找圆.diameter\",\"scale\":100}]"));   // 改名又改回后的紧凑重排
    CHECK(planParamTransplant(QStringLiteral("PlcWrite"), reg().paramSpecs(QStringLiteral("PlcWrite")), clipPlc, targetPlc).lstRefMismatch.isEmpty());
    quartz::abi::ParamSet targetPlc2;
    targetPlc2.set(QStringLiteral("rows"), QStringLiteral("[{\"key\":\"找圆.diameter\",\"scale\":10}]"));   // 真不同（倍率）
    CHECK(planParamTransplant(QStringLiteral("PlcWrite"), reg().paramSpecs(QStringLiteral("PlcWrite")), clipPlc, targetPlc2).lstRefMismatch
          == QStringList{QStringLiteral("输出分配表")});
    // 20260929 ZJH P5c：计算节点的规则同分配表的口径——键顺序与缩进不算不同，表达式不同照样拒
    quartz::abi::ParamSet clipCalc;
    clipCalc.set(QStringLiteral("rules"), QStringLiteral("[ {\"max\": 5, \"name\": \"a\", \"expr\": \"{找圆.r} > 1\"} ]"));
    quartz::abi::ParamSet targetCalc;
    targetCalc.set(QStringLiteral("rules"), QStringLiteral("[{\"expr\":\"{找圆.r} > 1\",\"max\":5,\"name\":\"a\"}]"));
    CHECK(planParamTransplant(QStringLiteral("Calc"), reg().paramSpecs(QStringLiteral("Calc")), clipCalc, targetCalc).lstRefMismatch.isEmpty());
    quartz::abi::ParamSet targetCalc2;
    targetCalc2.set(QStringLiteral("rules"), QStringLiteral("[{\"expr\":\"{找圆.r} > 2\",\"max\":5,\"name\":\"a\"}]"));
    CHECK(planParamTransplant(QStringLiteral("Calc"), reg().paramSpecs(QStringLiteral("Calc")), clipCalc, targetCalc2).lstRefMismatch
          == QStringList{QStringLiteral("规则")});
    quartz::abi::ParamSet clipSrc;
    clipSrc.set(QStringLiteral("imageFile"), QStringLiteral("D:/a.bmp"));
    const ParamTransplant src = planParamTransplant(QStringLiteral("ImageSource"), reg().paramSpecs(QStringLiteral("ImageSource")), clipSrc, quartz::abi::ParamSet());
    CHECK(src.params.keys().isEmpty());
    CHECK(src.lstFileLike.size() == 1);   // 文件类
}

