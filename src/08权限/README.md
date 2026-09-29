# 08权限（quartz_ui）

三个角色，一张能力表，代码只问能力不问角色。20260915 ZJH M8-T1 落地。

| 文件 | 放什么 |
|---|---|
| `Role.h` | `Operator / Engineer / Admin`，中文名与文件里的键 |
| `Capability.h/.cpp` | 能力枚举与唯一的角色到能力映射表（操作员：切方案、确认报警；工程师：全部减用户管理；管理员：全部） |
| `UserStore.h/.cpp` | 本地用户表 `config/users.json`：盐 + PBKDF2-HMAC-SHA256 哈希，绝不存明文；不能删/降级最后一个管理员。原子写，每次存成功同步刷新备份 `users.json.bak`。缺省账户 admin / engineer / operator（口令同名，首次上线改）只在主文件与备份**都不存在**时建 |
| `PermGuard.h/.cpp` | `require(Cap)`：有能力放行；没有就调组合根注入的提权函数（弹登录框，登上工程师/管理员当场放行） |

审计（"谁在何时把什么从 A 改成 B"）不在这里：用户名放在 `00工程底座/Audit.h`（`Audit::setUser/record`），
内核的 `Solution::setParam / replaceFlow`、`RecipeManager::switchTo`、系统设置各自 `Audit::record`，
落盘走既有的 `Logger::audit` + `AuditFileSink`。登录框与用户管理在 `09界面/登录/`。

总体计划写的是 SQLite；本机 Qt 没配 Sql 模块，先落 JSON（接口不变，换存储只动 `UserStore`）。

## 用户表损坏（2026-09-29 规范审查 P0-1）

启动时由 `UserStore::bootstrap` 读表，四种结局：

| 现场 | 软件怎么做 |
|---|---|
| `users.json` 与 `users.json.bak` 都不存在（首次上线） | 建三个缺省账户并落盘，登录后提示改口令 |
| `users.json` 读得出且至少有一个用户 | 正常使用 |
| `users.json` 读不出、被清空或不见了，`users.json.bak` 是好的 | 按备份恢复；坏文件改名为 `users.json.corrupt-<时间>` 留证后重写主文件；报一条警告 |
| 两份都读不出 | **不建缺省账户、不动任何文件**；谁也登不上，产线照常以操作员运行；报一条错误，登录框写明原因 |

原来的写法是「读失败就建 admin/admin 并写回」，断电截断一次就会把全部账户重置成公开口令，所以改成了上表。

**两份都坏时的恢复办法（只给管理员）**：先把 `config/users.json` 与 `config/users.json.bak` 拷走留证，
再从别处（另一台同版本机器、备份盘）拷一份好的 `users.json` 进来；实在没有，就把这两份都删掉后重启——
软件会当作首次上线重建出厂账户，**登录后立刻改掉三个出厂口令**。只删 `users.json` 不会重置：备份还在就按备份恢复。
