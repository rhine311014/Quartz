// 20260906 ZJH 参数不变量回归（延后项 ⑤ 落地）：守住 Ruling 18 两级 validate 钳制的坑——varDefault 必须落在
// [varMin,varMax] 内，否则 FlowEngine 首次 validate()（ParamSet::validate 缺键填 varDefault、越界钳边界）会把
// 界面回显的默认值钳成别的数，算子头文件里写的默认值与实际生效的默认值就对不上账。哨兵值（±1e9 约定，
// GeoCalcParams::valueMin/valueMax、OcrParams::charCountMax 等大量算子都用这套写法表示"不限"）额外要求对应
// 边界钳死在哨兵值本身——OcrParams.cpp 的 charCountMin 本波从 -1e9 改成 1 就是真实案例，如果当时 varMin 没
// 跟着留在 -1e9、varMax 没跟着是 1e9，这条不变量会立刻报警。顺带守 Enum 参数：默认值必须在 lstEnumValue 表内、
// lstEnumText/lstEnumValue 长度一致——默认值不在表内会让 ParamSet::validate 直接拒绝（见 ParamSet.cpp 的
// Enum 分支），算子第一次 applyParams 就失败，等于插件一加载就报错，界面却看不出哪里配错了
#include <doctest/doctest.h>
#include "ParamSpec.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
TEST_CASE("参数不变量: 全部已登记算子的 Int/Double 默认值落在[varMin,varMax]、哨兵值边界钳死、Enum 默认值在表内") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QStringList lstTypes = registry.typeNames();
    // 20260906 ZJH 插件目录必须真的扫到东西，不然下面的循环全是空转、这条用例常年"绿"但什么都没测——
    // 与既有几个算子测试"示例图缺失要响亮地失败"是同一条纪律，用 typeNames() 而不是写死清单，
    // 这样新增算子自动被这条不变量覆盖，不需要在这个文件里也维护一份类型名单
    REQUIRE(lstTypes.size() > 0);
    for (const QString& strType : lstTypes) {
        std::unique_ptr<ITool> pTool = registry.create(strType);
        REQUIRE_MESSAGE(pTool, "类型创建失败：" << strType.toStdString());
        for (const ParamSpec& spec : pTool->paramSpecs()) {
            const std::string strCtx = (strType + QStringLiteral("/") + spec.strKey).toStdString();
            if (spec.type == ParamType::Int || spec.type == ParamType::Double) {
                const bool bHasMin = spec.varMin.isValid();
                const bool bHasMax = spec.varMax.isValid();
                const double dDefault = spec.varDefault.toDouble();
                const double dMin = spec.varMin.toDouble();
                const double dMax = spec.varMax.toDouble();
                // 20260906 ZJH 不变量 1：默认值必须落在声明的 [varMin,varMax] 内（两端各自只在声明了才检查——
                // 目前项目里 Int/Double 参数全都声明了 varMin/varMax，但接口本身允许不声明，不能假设一定有）
                // 20260906 ZJH doctest 的 CHECK 系宏对表达式做运算符重载分解，复合布尔表达式（含 &&/||）会撞
                // "Expression Too Complex" 静态断言，要求整体额外包一层括号让它退化成"单个求值好的 bool"，
                // 不是把它拆成两个二元比较——这四处 CHECK_MESSAGE 都要包
                CHECK_MESSAGE((!bHasMin || dDefault >= dMin), strCtx << ": varDefault=" << dDefault << " < varMin=" << dMin);
                CHECK_MESSAGE((!bHasMax || dDefault <= dMax), strCtx << ": varDefault=" << dDefault << " > varMax=" << dMax);
                // 20260906 ZJH 不变量 2（Ruling 18 的坑）：哨兵值（|varDefault|>=1e9）必须让对应边界钳在哨兵值
                // 本身——正哨兵要求 varMax==varDefault，负哨兵要求 varMin==varDefault。否则两级 validate（界面
                // 一次、FlowEngine 加载再一次）会把哨兵钳成一个更窄的边界，"不限"就在用户毫无察觉的情况下
                // 悄悄变成"限制在某个具体数值"，是这一整批算子最容易踩、也最难在界面上看出来的坑
                if (std::abs(dDefault) >= 1e9) {
                    if (dDefault > 0) CHECK_MESSAGE((bHasMax && dMax == dDefault), strCtx << ": 正哨兵 varDefault=" << dDefault << " 要求 varMax 等于它，实际 varMax=" << dMax);
                    else              CHECK_MESSAGE((bHasMin && dMin == dDefault), strCtx << ": 负哨兵 varDefault=" << dDefault << " 要求 varMin 等于它，实际 varMin=" << dMin);
                }
            } else if (spec.type == ParamType::Enum) {
                // 20260906 ZJH 不变量 3：Enum 默认值必须在候选表内、显示文本与候选值一一对应——
                // 两者长度不一致时界面按下标配对会越界或错位，默认值不在表内时 ParamSet::validate 直接拒绝
                CHECK_MESSAGE(spec.lstEnumValue.contains(spec.varDefault), strCtx << ": varDefault 不在 lstEnumValue 表内");
                CHECK_MESSAGE(spec.lstEnumText.size() == spec.lstEnumValue.size(), strCtx << ": lstEnumText.size()=" << spec.lstEnumText.size() << " != lstEnumValue.size()=" << spec.lstEnumValue.size());
            }
        }
    }
}
