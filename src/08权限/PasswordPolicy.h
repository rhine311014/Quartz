#pragma once
// 20260925 ZJH B6：口令的两条规矩。
//   ① 出厂缺省账户 admin / engineer / operator 的口令与用户名相同（UserStore.h 头注），谁都猜得到；
//      登录之后若发现还是这种口令，提示「现在修改 / 稍后」（Ruling B6）。不给 users.json 加字段——
//      直接拿登录时敲的明文比，老安装一样覆盖到。
//   ② 改口令时新口令不能再犯同样的毛病。
// 纯函数，TestPermissions.cpp
#include <QString>

namespace quartz::ui {

// 20260925 ZJH 新口令至少几位。4 位只挡住「1」「a」这种一眼可猜的；再长交给现场自己的规矩
constexpr int kMinPasswordLength = 4;

// 20260925 ZJH 是不是「缺省式」弱口令：口令与用户名相同（不分大小写、忽略首尾空白），或口令为空
bool isDefaultLikePassword(const QString& strUser, const QString& strPassword);

// 20260925 ZJH 新口令有什么问题；返回空串 = 可以用。按用户最先会碰到的顺序查：
// 两次不一致 → 太短 → 与用户名相同（空口令算太短）
QString newPasswordProblem(const QString& strUser, const QString& strPassword, const QString& strConfirm);

}
