// 20260929 ZJH 规范审查 P2-a：这次合并进 06检测工具/00公共 的几样公共件，直接在单元层面钉住。
//   · AssetLock.h：四个训练型算子（形状匹配 / 差分比对 / 灰度匹配 / 形变匹配）共用的资产锁。原来只有形状匹配那份把键规范化，
//     另外三份照抄时漏了——同一份资产换种写法拿到两把锁。这里钉「等价写法 → 同一把锁、不同资产 → 不同的锁」；
//   · PlcWordCodec.h：「PLC 读」「PLC 写」共用的字编解码（原在 PLC 读目录里，PLC 写直接编它的源文件）。插件层的往返与超量程
//     由 TestCommTools 覆盖，这里只钉公共头自己的边界：取整规则、量程两端、字序；
//   · ToolHelpers.h 的 dbl()：七个 *Params.cpp 原来各抄一份；
//   · CheckItem.h 的 kUnlimited：「不限」哨兵的具名常量，数值与原来的 ±1e9 逐位相同
#include <doctest/doctest.h>
#include "AssetLock.h"
#include "CheckItem.h"
#include "PlcWordCodec.h"
#include "ToolHelpers.h"
#include <cmath>
#include <limits>

using namespace quartz::tools;
namespace abi = quartz::abi;

TEST_CASE("规范审查 P2-a 公共件: 资产锁——等价写法拿到同一把锁，不同资产拿到不同的锁") {
    // 20260929 ZJH 三组等价写法（与 AssetLock.h 文件头 Minor 3 那一段逐条对应）
    CHECK(normalizePathKey(QStringLiteral("D:/r/./a/x")) == normalizePathKey(QStringLiteral("D:/r/a/x")));   // `.` 消掉
    CHECK(normalizePathKey(QStringLiteral("D:/r//a/x")) == normalizePathKey(QStringLiteral("D:/r/a/x")));    // 重复分隔符
    CHECK(normalizePathKey(QStringLiteral("D:\\r\\a\\x")) == normalizePathKey(QStringLiteral("D:/r/a/x")));  // 反斜杠
#ifdef Q_OS_WIN
    // 20260929 ZJH NTFS 大小写不敏感：只在 Windows 上压平（类 Unix 大小写敏感，是两个文件）
    CHECK(normalizePathKey(QStringLiteral("D:/R/A/X")) == normalizePathKey(QStringLiteral("d:/r/a/x")));
#endif
    // 20260929 ZJH 同一份资产的两种写法 → 同一把锁（这正是差分比对 / 灰度匹配 / 形变匹配原来那三份做不到的）
    const std::shared_ptr<std::mutex> pA = assetLockFor(QStringLiteral("D:/recipes/assets/model"));
    const std::shared_ptr<std::mutex> pB = assetLockFor(QStringLiteral("D:\\recipes\\assets\\.\\model"));
    REQUIRE(pA);
    CHECK(pA.get() == pB.get());
    // 20260929 ZJH 不同资产 → 不同的锁（按主干名分锁，不是全局一把）
    const std::shared_ptr<std::mutex> pC = assetLockFor(QStringLiteral("D:/recipes/assets/other"));
    REQUIRE(pC);
    CHECK(pC.get() != pA.get());
}

TEST_CASE("规范审查 P2-a 公共件: PLC 字编解码——取整规则、量程两端、字序") {
    QVector<quint16> vec;   // 打包输出
    // 20260929 ZJH 取整：半数远离零（与原来的 llround 同一规则），65535.4 → 65535 在量程内、65535.5 → 65536 超量程
    CHECK(plcEncodeValue(65535.4, PlcWordFormat::U16, PlcWordOrder::HighFirst, &vec));
    REQUIRE(vec.size() == 1);
    CHECK(vec[0] == 65535);
    CHECK_FALSE(plcEncodeValue(65535.5, PlcWordFormat::U16, PlcWordOrder::HighFirst, &vec));
    CHECK(vec.size() == 1);   // 拒绝时一个字都不追加
    // 20260929 ZJH 有符号 16 位两端；-0.4 取整为 0（在无符号量程内）
    vec.clear();
    CHECK(plcEncodeValue(-32768.0, PlcWordFormat::S16, PlcWordOrder::HighFirst, &vec));
    CHECK_FALSE(plcEncodeValue(-32768.6, PlcWordFormat::S16, PlcWordOrder::HighFirst, &vec));
    CHECK(plcEncodeValue(-0.4, PlcWordFormat::U16, PlcWordOrder::HighFirst, &vec));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0] == 0x8000);   // -32768 的位模式
    CHECK(vec[1] == 0);
    // 20260929 ZJH 超出 long long 与 float 范围的有限值一律拒绝（P1 修过的缺陷：MSVC 的 llround 在这里返回 0）
    vec.clear();
    CHECK_FALSE(plcEncodeValue(1e19, PlcWordFormat::S32, PlcWordOrder::HighFirst, &vec));
    CHECK_FALSE(plcEncodeValue(1e39, PlcWordFormat::F32, PlcWordOrder::HighFirst, &vec));
    CHECK_FALSE(plcEncodeValue(std::numeric_limits<double>::quiet_NaN(), PlcWordFormat::U16, PlcWordOrder::HighFirst, &vec));
    CHECK(vec.isEmpty());
    // 20260929 ZJH 字序：同一个 s32 两种字序的字必须互为倒序，解回来都等于原值
    QVector<quint16> vecHi, vecLo;   // 高位字在前 / 低位字在前
    REQUIRE(plcEncodeValue(-123456.0, PlcWordFormat::S32, PlcWordOrder::HighFirst, &vecHi));
    REQUIRE(plcEncodeValue(-123456.0, PlcWordFormat::S32, PlcWordOrder::LowFirst, &vecLo));
    REQUIRE(vecHi.size() == 2);
    REQUIRE(vecLo.size() == 2);
    CHECK(vecHi[0] == vecLo[1]);
    CHECK(vecHi[1] == vecLo[0]);
    CHECK(plcDecodeValue(vecHi, 0, PlcWordFormat::S32, PlcWordOrder::HighFirst) == -123456.0);
    CHECK(plcDecodeValue(vecLo, 0, PlcWordFormat::S32, PlcWordOrder::LowFirst) == -123456.0);
    // 20260929 ZJH 文字 ↔ 枚举：认不出的按最保守的 u16 / 高位字在前
    CHECK(plcFormatFromText(QStringLiteral("f32")) == PlcWordFormat::F32);
    CHECK(plcFormatFromText(QStringLiteral("乱写")) == PlcWordFormat::U16);
    CHECK(plcOrderFromText(QStringLiteral("lowFirst")) == PlcWordOrder::LowFirst);
    CHECK(plcOrderFromText(QString()) == PlcWordOrder::HighFirst);
    CHECK(plcWordsPerValue(PlcWordFormat::S16) == 1);
    CHECK(plcWordsPerValue(PlcWordFormat::F32) == 2);
}

TEST_CASE("规范审查 P2-a 公共件: dbl() 填好双精度规格的量程与提示；kUnlimited 与原来的 ±1e9 逐位相同") {
    const abi::ParamSpec s = dbl("minScore", "最低分数", abi::ParamTier::Field, "匹配", 0.5, 0.0, 1.0, "低于它的不算找到");
    CHECK(s.strKey == QStringLiteral("minScore"));
    CHECK(s.type == abi::ParamType::Double);
    CHECK(s.varDefault.toDouble() == 0.5);
    CHECK(s.varMin.toDouble() == 0.0);
    CHECK(s.varMax.toDouble() == 1.0);
    CHECK(s.strTip == QStringLiteral("低于它的不算找到"));
    // 20260929 ZJH 哨兵的数值不许变：存盘的方案、记录库里的 min / max 都是按 ±1e9 写的
    CHECK(abi::kUnlimited == 1e9);
    const abi::CheckItem it{};   // 缺省限值 = 不限
    CHECK(it.dMin == -1e9);
    CHECK(it.dMax == 1e9);
    CHECK(abi::CheckItem::unlimited(it.dMin));
    CHECK(abi::CheckItem::unlimited(it.dMax));
    CHECK_FALSE(abi::CheckItem::unlimited(999999999.0));
    CHECK(abi::CheckItem::inRange(12345.0, it.dMin, it.dMax));   // 两边都不限：任何有限值都在范围内
}
