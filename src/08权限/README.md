# 08权限（quartz_ui）

三个角色，一张能力表，代码只问能力不问角色。20260915 ZJH M8-T1 落地。

| 文件 | 放什么 |
|---|---|
| `Role.h` | `Operator / Engineer / Admin`，中文名与文件里的键 |
| `Capability.h/.cpp` | 能力枚举与唯一的角色到能力映射表（操作员：切方案、确认报警；工程师：全部减用户管理；管理员：全部） |
| `UserStore.h/.cpp` | 本地用户表 `config/users.json`：盐 + PBKDF2-HMAC-SHA256 哈希，绝不存明文；不能删/降级最后一个管理员。缺省账户 admin / engineer / operator（口令同名，首次上线改） |
| `PermGuard.h/.cpp` | `require(Cap)`：有能力放行；没有就调组合根注入的提权函数（弹登录框，登上工程师/管理员当场放行） |

审计（"谁在何时把什么从 A 改成 B"）不在这里：用户名放在 `00工程底座/Audit.h`（`Audit::setUser/record`），
内核的 `Solution::setParam / replaceFlow`、`RecipeManager::switchTo`、系统设置各自 `Audit::record`，
落盘走既有的 `Logger::audit` + `AuditFileSink`。登录框与用户管理在 `09界面/登录/`。

总体计划写的是 SQLite；本机 Qt 没配 Sql 模块，先落 JSON（接口不变，换存储只动 `UserStore`）。
