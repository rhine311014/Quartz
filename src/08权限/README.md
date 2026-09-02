# 08权限（quartz_ui）

三个角色，一张能力表，代码只问能力不问角色。

| 文件 | 放什么 |
|---|---|
| `Role.h` | `Operator / Engineer / Admin` |
| `Capability.h/.cpp` | 能力枚举与唯一的角色到能力映射表 |
| `PermGuard.h/.cpp` | `require(Cap, parent)`：没权限弹登录框当场提权 |
| `AuditLog.h/.cpp` | 谁在何时把什么从 A 改成 B |
