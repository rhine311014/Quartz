// 20260915 ZJH M8-T1：能力表（操作员只能切方案/确认报警，工程师全部减用户管理，管理员全部）、用户表（PBKDF2 同盐同结果/
// 不同盐不同结果、缺省账户、验证、最后一个管理员不许删/降级、存读往返）、权限门（放行/提权/拒绝、注入假登录框）
#include <doctest/doctest.h>
#include "Capability.h"
#include "LoginThrottle.h"   // 20261029 ZJH 审核 A8-7：登录连错的递增延时
#include "Audit.h"            // 20261111 ZJH S5：下面 ScopedAuditActor 用例读 / 写审计用户
#include "PermGuard.h"
#include "ScopedAuditActor.h"   // 20261111 ZJH S5：从已删的 TestParamSnapshots 搬来的用例的被测
#include "UserStore.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
using namespace quartz::ui;

// 20261029 ZJH 审核 A8-7：登录连错的递增延时——不到 5 次不延时；第 5 次 1 s、之后翻倍、封顶 30 s；按账户各记各的；成功清零；时刻注入
TEST_CASE("audit A8-7 LoginThrottle: no delay below five failures, then 1 s doubling up to 30 s, per account, cleared by a success") {
    CHECK(loginDelayAfterFailures(0) == 0);        // 20261029 ZJH 没错
    CHECK(loginDelayAfterFailures(4) == 0);        // 20261029 ZJH 错 4 次：不延时
    CHECK(loginDelayAfterFailures(5) == 1000);     // 20261029 ZJH 第 5 次：1 s
    CHECK(loginDelayAfterFailures(6) == 2000);     // 20261029 ZJH 翻倍
    CHECK(loginDelayAfterFailures(7) == 4000);
    CHECK(loginDelayAfterFailures(9) == 16000);
    CHECK(loginDelayAfterFailures(10) == 30000);   // 20261029 ZJH 32 s 封顶到 30 s
    CHECK(loginDelayAfterFailures(1000) == 30000);  // 20261029 ZJH 很大的次数不溢出
    LoginThrottle th;                              // 20261029 ZJH 独立的一份（不碰进程单例）
    for (int i = 0; i < 4; ++i) CHECK(th.recordFailure(QStringLiteral("eng"), 100) == 0);   // 20261029 ZJH 前 4 次不用等
    CHECK(th.remainingMs(QStringLiteral("eng"), 100) == 0);
    CHECK(th.recordFailure(QStringLiteral("eng"), 100) == 1000);     // 20261029 ZJH 第 5 次：等 1 s
    CHECK(th.remainingMs(QStringLiteral("eng"), 600) == 500);        // 20261029 ZJH 过了 0.5 s 还剩 0.5 s
    CHECK(th.remainingMs(QStringLiteral(" eng "), 600) == 500);      // 20261029 ZJH 首尾空白不算另一个账户
    CHECK(th.remainingMs(QStringLiteral("eng"), 1100) == 0);         // 20261029 ZJH 到点
    CHECK(th.remainingMs(QStringLiteral("adm"), 600) == 0);          // 20261029 ZJH 别的账户不受牵连
    CHECK(th.recordFailure(QStringLiteral("eng"), 2000) == 2000);    // 20261029 ZJH 第 6 次：翻倍
    CHECK(th.remainingMs(QStringLiteral("eng"), 2000) == 2000);
    CHECK(th.failures(QStringLiteral("eng")) == 6);
    th.recordSuccess(QStringLiteral("eng"));                         // 20261029 ZJH 登上一次
    CHECK(th.failures(QStringLiteral("eng")) == 0);                  // 20261029 ZJH 清零
    CHECK(th.remainingMs(QStringLiteral("eng"), 2000) == 0);         // 20261029 ZJH 等待也清掉
    CHECK(th.recordFailure(QStringLiteral("eng"), 3000) == 0);       // 20261029 ZJH 清零后再错一次不延时
    CHECK(LoginThrottle::nowMs() >= 0);                              // 20261029 ZJH 单调钟可取
}

// 20260929 ZJH M9 C4（裁定 M9-j，先红后绿）：设备设置——工程师、管理员有，操作员没有；有中文名、进全量清单
TEST_CASE("Capability: 设备设置（M9 C4）") {
    CHECK_FALSE(roleHas(Role::Operator, Capability::EditDevice));
    CHECK(roleHas(Role::Engineer, Capability::EditDevice));
    CHECK(roleHas(Role::Admin, Capability::EditDevice));
    CHECK(capabilityName(Capability::EditDevice) == QStringLiteral("设备设置"));
    CHECK(allCapabilities().contains(Capability::EditDevice));
}

// 20261102 ZJH 决定 U2 删 BV：「对位设置」（原 11 号）随对位页退役——数值空着不复用、后面的能力不前移；全量清单里没有它，越界的值没有名字
TEST_CASE("Capability: retired alignment settings leave value 11 unused (U2)") {
    CHECK(static_cast<int>(Capability::EditDevice) == 10);                                              // 20261102 ZJH 前面的不动
    CHECK(static_cast<int>(Capability::TakeOverLine) == static_cast<int>(Capability::EditDevice) + 2);   // 20261102 ZJH 跳过退役的 11
    for (Capability c : allCapabilities()) CHECK(static_cast<int>(c) != 11);                            // 20261102 ZJH 清单里没有退役的值
    CHECK(capabilityName(static_cast<Capability>(11)).isEmpty());                                       // 20261102 ZJH 退役的值没有界面名
}

// 20261015 ZJH Q13a-T5 接管产线（写入权限）：工程师、管理员有，操作员没有（照 MERLIC 建议只给选定用户组）；有中文名、进全量清单、追加在末尾
TEST_CASE("Capability: take over the line (Q13a-T5)") {
    CHECK_FALSE(roleHas(Role::Operator, Capability::TakeOverLine));                  // 20261015 ZJH 操作员不能从 PLC 手里拿控制权
    CHECK(roleHas(Role::Engineer, Capability::TakeOverLine));                        // 20261015 ZJH 工程师能
    CHECK(roleHas(Role::Admin, Capability::TakeOverLine));                           // 20261015 ZJH 管理员能
    CHECK(capabilityName(Capability::TakeOverLine) == QStringLiteral("接管产线"));    // 20261015 ZJH 中文名（登录框提示用）
    CHECK(allCapabilities().contains(Capability::TakeOverLine));                     // 20261015 ZJH 进全量清单
    CHECK(static_cast<int>(Capability::TakeOverLine) == 12);   // 20261015 ZJH 追加在末尾（20261102 ZJH 原写「= EditAlign + 1」，EditAlign 退役后钉死数值）
}

// 20261020 ZJH Q15b 通讯设置（取舍 B-e）：工程师、管理员有，操作员没有；有中文名、进全量清单、追加在末尾
TEST_CASE("Capability: communication settings (Q15b)") {
    CHECK_FALSE(roleHas(Role::Operator, Capability::EditComm));                      // 20261020 ZJH 操作员不能改通讯插件实例
    CHECK(roleHas(Role::Engineer, Capability::EditComm));                            // 20261020 ZJH 工程师能
    CHECK(roleHas(Role::Admin, Capability::EditComm));                               // 20261020 ZJH 管理员能
    CHECK(capabilityName(Capability::EditComm) == QStringLiteral("通讯设置"));        // 20261020 ZJH 中文名（登录框提示用）
    CHECK(allCapabilities().contains(Capability::EditComm));                         // 20261020 ZJH 进全量清单
    CHECK(static_cast<int>(Capability::EditComm) == static_cast<int>(Capability::TakeOverLine) + 1);   // 20261020 ZJH 追加在末尾
}

namespace {
// 20260929 ZJH 规范审查 P0-1 用例的两个小工具：原样写 / 原样读一个文件（模拟断电截断、磁盘坏块、手工改坏）
void writeRaw(const QString& strPath, const QByteArray& baBytes) {
    QFile f(strPath);                                   // 目标文件
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    REQUIRE(f.write(baBytes) == baBytes.size());        // 写全了才算造好了现场
}
QByteArray readRaw(const QString& strPath) {
    QFile f(strPath);                                   // 被读的文件
    if (!f.open(QIODevice::ReadOnly)) return QByteArray("<打不开>");
    return f.readAll();                                 // 整份内容，用来比「有没有被动过」
}
// 20260929 ZJH 造一份「管理员口令已改过」的用户表并落盘（主文件 + 备份）——恢复类用例的起点
void saveChangedTable(const QString& strPath) {
    UserStore store;
    store.ensureDefaults();
    QString strErr;
    REQUIRE(store.setPassword(QStringLiteral("admin"), QStringLiteral("s3cret"), &strErr));
    REQUIRE(store.save(strPath, &strErr));
}
}   // namespace

TEST_CASE("Capability: 角色到能力的映射表") {
    CHECK(roleHas(Role::Operator, Capability::SwitchRecipe));
    CHECK(roleHas(Role::Operator, Capability::AckAlarm));
    CHECK_FALSE(roleHas(Role::Operator, Capability::EnterSetup));
    CHECK_FALSE(roleHas(Role::Operator, Capability::EditParams));
    CHECK_FALSE(roleHas(Role::Operator, Capability::SystemSettings));
    CHECK(roleHas(Role::Engineer, Capability::EnterSetup));
    CHECK(roleHas(Role::Engineer, Capability::Calibrate));
    CHECK_FALSE(roleHas(Role::Engineer, Capability::ManageUsers));
    for (Capability c : allCapabilities()) CHECK(roleHas(Role::Admin, c));
    CHECK(capabilityName(Capability::EnterSetup) == "进入调机");
    Role r = Role::Operator;
    CHECK(roleFromKey(QStringLiteral("admin"), &r)); CHECK(r == Role::Admin);
    CHECK_FALSE(roleFromKey(QStringLiteral("root"), &r));
    CHECK(roleKey(Role::Engineer) == "engineer");
}

TEST_CASE("UserStore: PBKDF2、缺省账户、验证、规则、存读往返") {
    const QByteArray a = UserStore::pbkdf2("secret", "salt-1", 1000);
    const QByteArray b = UserStore::pbkdf2("secret", "salt-1", 1000);
    const QByteArray c = UserStore::pbkdf2("secret", "salt-2", 1000);
    const QByteArray d = UserStore::pbkdf2("Secret", "salt-1", 1000);
    CHECK(a.size() == 32);
    CHECK(a == b);
    CHECK(a != c);
    CHECK(a != d);
    UserStore store;
    store.ensureDefaults();
    REQUIRE(store.users().size() == 3);
    Role role = Role::Operator;
    CHECK(store.verify(QStringLiteral("admin"), QStringLiteral("admin"), &role));
    CHECK(role == Role::Admin);
    CHECK_FALSE(store.verify(QStringLiteral("admin"), QStringLiteral("wrong"), &role));
    CHECK_FALSE(store.verify(QStringLiteral("nobody"), QStringLiteral("admin"), &role));
    QString strErr;
    CHECK_FALSE(store.removeUser(QStringLiteral("admin"), &strErr));   // 最后一个管理员
    CHECK(strErr.contains("最后一个管理员"));
    CHECK_FALSE(store.setRole(QStringLiteral("admin"), Role::Operator, &strErr));
    CHECK(store.addUser(QStringLiteral("boss"), Role::Admin, QStringLiteral("pw"), &strErr));
    CHECK(store.removeUser(QStringLiteral("admin"), &strErr));   // 现在有两个管理员，删一个可以
    CHECK_FALSE(store.addUser(QStringLiteral("boss"), Role::Operator, QStringLiteral("x"), &strErr));   // 重名
    CHECK_FALSE(store.addUser(QStringLiteral(" "), Role::Operator, QStringLiteral("x"), &strErr));      // 空名
    CHECK(store.setPassword(QStringLiteral("operator"), QStringLiteral("newpw"), &strErr));
    CHECK(store.verify(QStringLiteral("operator"), QStringLiteral("newpw"), &role));
    CHECK_FALSE(store.verify(QStringLiteral("operator"), QStringLiteral("operator"), &role));
    // 存读往返：文件里只有盐与哈希
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("sub/users.json"));
    REQUIRE(store.save(strPath, &strErr));
    UserStore back;
    REQUIRE(back.load(strPath, &strErr));
    CHECK(back.users().size() == store.users().size());
    CHECK(back.verify(QStringLiteral("operator"), QStringLiteral("newpw"), &role));
    CHECK(back.verify(QStringLiteral("boss"), QStringLiteral("pw"), &role));
    CHECK(role == Role::Admin);
    UserStore none;
    CHECK(none.load(QDir(tmp.path()).filePath(QStringLiteral("nope.json")), &strErr));   // 不存在 = 空表
    CHECK(none.users().isEmpty());
}

// 20260929 ZJH 规范审查 P0-1（安全）：原来组合根「读失败 → 表空 → 建 admin/admin 并写回」，而 save 又是先截断再写、
// 不查结果——写到一半断电 / 磁盘满，下次启动全部账户就被重置成公开口令。用户 09-29 裁定：读坏先退备份，
// 两份都坏只剩操作员、不自动建缺省账户、不动坏文件；只有两份都不存在（首次上线）才建缺省
TEST_CASE("UserStore 规范审查 P0-1: 主文件读坏且没有备份——不许冒出 admin/admin，坏文件原样留着") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));
    const QByteArray baBroken("{\"users\": [ {\"name\": \"admin\", \"role\": \"adm");   // 断电截断在半截
    writeRaw(strPath, baBroken);
    UserStore store;
    QString strDetail;
    CHECK(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::Corrupt);
    CHECK(store.users().isEmpty());
    Role role = Role::Operator;
    CHECK_FALSE(store.verify(QStringLiteral("admin"), QStringLiteral("admin"), &role));
    CHECK(readRaw(strPath) == baBroken);                  // 证据不许被缺省表盖掉
    CHECK_FALSE(QFile::exists(UserStore::backupPathOf(strPath)));
    CHECK_FALSE(strDetail.isEmpty());
}

TEST_CASE("UserStore 规范审查 P0-1: 首次上线（两份都不存在）才建缺省账户，主文件与备份一起落盘") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("sub/users.json"));   // 目录也不存在
    UserStore store;
    QString strDetail;
    CHECK(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::CreatedDefaults);
    CHECK(store.users().size() == 3);
    Role role = Role::Operator;
    CHECK(store.verify(QStringLiteral("admin"), QStringLiteral("admin"), &role));
    CHECK(QFile::exists(strPath));
    CHECK(QFile::exists(UserStore::backupPathOf(strPath)));
    CHECK(readRaw(UserStore::backupPathOf(strPath)) == readRaw(strPath));
}

TEST_CASE("UserStore 规范审查 P0-1: 主文件读坏、备份是好的——按备份恢复，坏文件改名留证，主文件重写成好的") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));
    saveChangedTable(strPath);
    writeRaw(strPath, QByteArray("garbage"));             // 主文件坏了，备份还是上一次存好的那份
    UserStore store;
    QString strDetail;
    CHECK(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::RecoveredFromBackup);
    Role role = Role::Operator;
    CHECK(store.verify(QStringLiteral("admin"), QStringLiteral("s3cret"), &role));
    CHECK_FALSE(store.verify(QStringLiteral("admin"), QStringLiteral("admin"), &role));
    UserStore reread;                                     // 主文件已被重写成好的
    QString strErr;
    CHECK(reread.load(strPath, &strErr));
    CHECK(reread.users().size() == 3);
    const QStringList lstAside = QDir(tmp.path()).entryList({QStringLiteral("users.json.corrupt-*")}, QDir::Files);
    REQUIRE(lstAside.size() == 1);                        // 坏文件改名留证，不是删掉
    CHECK(readRaw(QDir(tmp.path()).filePath(lstAside.first())) == QByteArray("garbage"));
    CHECK(strDetail.contains(lstAside.first()));          // 说明里点名改成了什么
}

TEST_CASE("UserStore 规范审查 P0-1: 主文件不见了、备份还在——按备份恢复，不当成首次上线") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));
    saveChangedTable(strPath);
    REQUIRE(QFile::remove(strPath));                      // 误删了主文件
    UserStore store;
    QString strDetail;
    CHECK(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::RecoveredFromBackup);
    Role role = Role::Operator;
    CHECK(store.verify(QStringLiteral("admin"), QStringLiteral("s3cret"), &role));
    CHECK_FALSE(store.verify(QStringLiteral("admin"), QStringLiteral("admin"), &role));
    CHECK(QFile::exists(strPath));
}

TEST_CASE("UserStore 规范审查 P0-1: 主文件与备份都读坏——只剩操作员，两份文件都不动") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));
    writeRaw(strPath, QByteArray("bad-main"));
    writeRaw(UserStore::backupPathOf(strPath), QByteArray("bad-bak"));
    UserStore store;
    QString strDetail;
    CHECK(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::Corrupt);
    CHECK(store.users().isEmpty());
    CHECK(readRaw(strPath) == QByteArray("bad-main"));
    CHECK(readRaw(UserStore::backupPathOf(strPath)) == QByteArray("bad-bak"));
}

TEST_CASE("UserStore 规范审查 P0-1: 合法 JSON 但一个用户都没有——按读坏处理，不建缺省账户") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));
    writeRaw(strPath, QByteArray("{\"users\": []}"));    // 界面上删不到零个管理员，出现空表只能是被改坏
    UserStore store;
    QString strDetail;
    CHECK(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::Corrupt);
    CHECK(store.users().isEmpty());
    Role role = Role::Operator;
    CHECK_FALSE(store.verify(QStringLiteral("admin"), QStringLiteral("admin"), &role));
}

TEST_CASE("UserStore 规范审查 P0-1: save 原子写——目标只读时报失败、旧内容一个字节不动；写成功时备份与主文件一致") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));
    saveChangedTable(strPath);
    const QByteArray baBefore = readRaw(strPath);
    CHECK(readRaw(UserStore::backupPathOf(strPath)) == baBefore);   // 存成功即刷新备份
    REQUIRE(QFile::setPermissions(strPath, QFileDevice::ReadOwner | QFileDevice::ReadUser));   // 只读：替换必失败
    UserStore other;
    other.ensureDefaults();
    QString strErr;
    CHECK_FALSE(other.save(strPath, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(readRaw(strPath) == baBefore);
    // 20260929 ZJH 还原可写，QTemporaryDir 才删得掉它
    QFile::setPermissions(strPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser);
}

// 20261029 ZJH 审核 A4-8：用户表的 iterations 原来只做 toInt(10000)——改成 20 亿，登录框一按「登录」界面线程就算二十亿次 HMAC 卡死
// （停止按钮也按不下）；改成 0 / 负数退化成单次 HMAC。照方案口令（SolutionLock.cpp）同一口径：不在 1000–1000 万、不是整数的数，
// 按坏表处理——走 bootstrap 既有的「主文件读坏 → 退到备份」那条路
TEST_CASE("审核 A4-8 UserStore：iterations 不在 1000–1000 万或不是整数按坏表处理，bootstrap 退到备份而不是去算二十亿次") {
    QTemporaryDir tmp;   // 20261029 ZJH 临时目录（不碰现场的 config/users.json）
    REQUIRE(tmp.isValid());
    const QString strPath = QDir(tmp.path()).filePath(QStringLiteral("users.json"));   // 20261029 ZJH 主文件
    saveChangedTable(strPath);                                   // 20261029 ZJH 主文件与备份都是好的（admin 口令 s3cret）
    const QByteArray baGood = readRaw(strPath);                  // 20261029 ZJH 好表原文
    const QByteArray baKey("\"iterations\": 10000");             // 20261029 ZJH 要改坏的那一段（Indented 格式下的写法）
    REQUIRE(baGood.contains(baKey));
    // 20261029 ZJH 把第一个用户（admin）的迭代次数换成 sz，交回改好的原文
    const auto withIter = [&baGood, &baKey](const char* sz) {
        QByteArray ba = baGood;   // 20261029 ZJH 从好表起步
        ba.replace(ba.indexOf(baKey), baKey.size(), QByteArray("\"iterations\": ") + sz);
        return ba;                // 20261029 ZJH 改坏的原文
    };
    writeRaw(strPath, withIter("2000000000"));                   // 20261029 ZJH 主文件被改成二十亿次
    UserStore store;          // 20261029 ZJH 组合根那张表
    QString strDetail;        // 20261029 ZJH bootstrap 的说明
    // 20261029 ZJH 用 REQUIRE：修复前这里读成 Loaded，后面的 verify 会在用例线程里算二十亿次
    REQUIRE(UserStore::bootstrap(store, strPath, &strDetail) == UserStore::BootResult::RecoveredFromBackup);
    Role role = Role::Operator;   // 20261029 ZJH 验证交回的角色
    CHECK(store.verify(QStringLiteral("admin"), QStringLiteral("s3cret"), &role));   // 20261029 ZJH 按备份恢复的表照常能登
    CHECK(role == Role::Admin);
    // 20261029 ZJH 逐个坏值直接 load：0、负数、差一的两端、非整数、字符串一律拒
    for (const char* sz : {"0", "-5", "999", "10000001", "10000.5", "\"10000\""}) {
        writeRaw(strPath, withIter(sz));
        UserStore one;        // 20261029 ZJH 读这一份
        QString strErr;       // 20261029 ZJH 读不出的原因
        INFO("iterations = ", std::string(sz));   // 20261029 ZJH 转 std::string：doctest 对 const char* 打地址
        CHECK_FALSE(one.load(strPath, &strErr));
        CHECK_FALSE(strErr.isEmpty());
    }
    // 20261029 ZJH 两端照收（只读不验：1000 万次的 verify 要算好几秒）
    for (const char* sz : {"1000", "10000000"}) {
        writeRaw(strPath, withIter(sz));
        UserStore one;        // 20261029 ZJH 读这一份
        QString strErr;       // 20261029 ZJH 读不出的原因
        INFO("iterations = ", std::string(sz));
        CHECK_MESSAGE(one.load(strPath, &strErr), strErr.toStdString());
    }
}

TEST_CASE("PermGuard: 放行 / 提权 / 拒绝") {
    PermGuard& g = PermGuard::instance();
    g.logout();
    CHECK(g.role() == Role::Operator);
    CHECK(g.user() == "操作员");
    CHECK(g.can(Capability::SwitchRecipe));
    CHECK_FALSE(g.can(Capability::EnterSetup));
    g.setElevateFn(nullptr);
    CHECK_FALSE(g.require(Capability::EnterSetup));   // 没注入登录框：拒绝
    int nAsked = 0;
    g.setElevateFn([&](Capability) { ++nAsked; return false; });   // 用户取消
    CHECK_FALSE(g.require(Capability::EnterSetup));
    CHECK(nAsked == 1);
    g.setElevateFn([&](Capability) { ++nAsked; g.login(QStringLiteral("eng"), Role::Engineer); return true; });
    CHECK(g.require(Capability::EnterSetup));
    CHECK(nAsked == 2);
    CHECK(g.user() == "eng");
    CHECK(g.require(Capability::EnterSetup));   // 已经有能力：不再问
    CHECK(nAsked == 2);
    CHECK_FALSE(g.can(Capability::ManageUsers));
    g.setElevateFn([&](Capability) { g.login(QStringLiteral("op2"), Role::Operator); return true; });   // 登成了操作员
    CHECK_FALSE(g.require(Capability::ManageUsers));   // 登录成功但能力仍不够 → 拒绝
    int nChanged = 0;
    // 20260925 ZJH **必须带上下文对象**。原先这里是无上下文的 connect：PermGuard 是进程级单例，
    // 本用例结束后这条连接还挂在它上面，而 lambda 捕获的 nChanged 已经随栈帧没了——
    // 之后**任何**用例只要发一次 userChanged（登录/注销），就往一块已销毁的栈上写，当场 SIGSEGV。
    // 此前没炸只是因为从没有别的用例在它之后发过这个信号；A2 给属性面板加提交闸、
    // 用例里要登一个工程师，第一次撞上。ctx 随用例结束析构，Qt 自动断开连接
    QObject ctx;
    QObject::connect(&g, &PermGuard::userChanged, &ctx, [&](const QString&, Role) { ++nChanged; });
    g.logout();
    CHECK(nChanged == 1);
    g.setElevateFn(nullptr);
}

TEST_CASE("PermGuard: reconfirm——已经有能力也强制再验一次身份；取消、登成没能力的账号、没注入都拒") {
    // 20260927 ZJH ③ P3：「打开试跑真发」用它。调机态里的人都有编辑流程能力，require 从不问口令，
    // 工程师走开留下的开关谁都能按——所以这里不看当前角色，一律弹登录框
    PermGuard& g = PermGuard::instance();
    g.login(QStringLiteral("eng"), Role::Engineer);
    REQUIRE(g.can(Capability::EditFlow));
    g.setElevateFn(nullptr);
    CHECK_FALSE(g.reconfirm(Capability::EditFlow));   // 没注入登录框：拒绝（不因为已有能力就放行）
    int nAsked = 0;
    g.setElevateFn([&](Capability) { ++nAsked; return false; });   // 用户取消
    CHECK_FALSE(g.reconfirm(Capability::EditFlow));
    CHECK(nAsked == 1);                                             // 已经有能力也问了
    g.setElevateFn([&](Capability) { ++nAsked; g.login(QStringLiteral("eng"), Role::Engineer); return true; });
    CHECK(g.reconfirm(Capability::EditFlow));
    CHECK(nAsked == 2);
    CHECK(g.reconfirm(Capability::EditFlow));   // 每次都问，不记「刚确认过」
    CHECK(nAsked == 3);
    g.setElevateFn([&](Capability) { g.login(QStringLiteral("op2"), Role::Operator); return true; });   // 登成了操作员
    CHECK_FALSE(g.reconfirm(Capability::EditFlow));   // 登录成功但能力不够 → 拒绝
    g.setElevateFn(nullptr);
    g.logout();
}

// 20261111 ZJH S5：本条原在 TestParamSnapshots.cpp（20260925 P1 复查 R3「审计记在谁头上」）。那份文件随节点设置窗口的逐节点快照（ParamSnapshots）一起删了，
// 但 ScopedAuditActor 本身还在被 LineRuntime / 模板页 / 编辑器 / 运行画面 / 组合根用（系统代人做的事：强制退出调机态等记在「系统」名下），
// 它的唯一用例不能跟着没了——搬到权限用例里
TEST_CASE("R3 audit: inside the guard the audit user is the named actor, leaving the scope puts the previous one back") {
    using quartz::foundation::Audit;
    const QString strBefore = Audit::user();                // 20261111 ZJH 进来时的审计用户（用例末尾还原，别把进程级状态留给后面的用例）
    Audit::setUser(QStringLiteral("操作员"));
    {
        quartz::ui::ScopedAuditActor actor(QStringLiteral("系统（降权回滚）"));
        CHECK(Audit::user() == QStringLiteral("系统（降权回滚）"));   // 20261111 ZJH 守卫内记在指定名字头上
    }
    CHECK(Audit::user() == QStringLiteral("操作员"));       // 20261111 ZJH 出作用域换回原来那个
    Audit::setUser(strBefore);
}
