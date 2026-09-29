// 20260915 ZJH M8-T1：能力表（操作员只能切方案/确认报警，工程师全部减用户管理，管理员全部）、用户表（PBKDF2 同盐同结果/
// 不同盐不同结果、缺省账户、验证、最后一个管理员不许删/降级、存读往返）、权限门（放行/提权/拒绝、注入假登录框）
#include <doctest/doctest.h>
#include "Capability.h"
#include "PermGuard.h"
#include "UserStore.h"
#include <QDir>
#include <QTemporaryDir>
using namespace quartz::ui;

// 20260929 ZJH M9 C4（裁定 M9-j，先红后绿）：设备设置——工程师、管理员有，操作员没有；有中文名、进全量清单
TEST_CASE("Capability: 设备设置（M9 C4）") {
    CHECK_FALSE(roleHas(Role::Operator, Capability::EditDevice));
    CHECK(roleHas(Role::Engineer, Capability::EditDevice));
    CHECK(roleHas(Role::Admin, Capability::EditDevice));
    CHECK(capabilityName(Capability::EditDevice) == QStringLiteral("设备设置"));
    CHECK(allCapabilities().contains(Capability::EditDevice));
}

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
