#pragma once
// 20260929 ZJH P6a（设计 docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md §1 P6a、裁定 P6-a / P6-b / P6-h）：界面语言。
// 源文字是中文（写在 tr() / QCoreApplication::translate() 里），英文译文在 resources/i18n/quartz_en.ts（scripts/i18n.py 维护），
// 构建时 lrelease 成 .qm、嵌进程序的 :/i18n/。语言在系统设置里选、**重启生效**：进程里建第一个窗口之前调一次 install，
// 之后不再换——界面文字都在构造时设好，运行时重译要给每个窗口补 retranslate（裁定 P6-b）
#include <QString>
#include <QStringList>

namespace quartz::ui::i18n {

// 20260929 ZJH 认得的语言代码，第一个是缺省：{"zh", "en"}
QStringList languageCodes();
// 20260929 ZJH 下拉里给人看的名字——各用各自的语言写（「中文」「English」），切到哪种语言都认得出来；认不出的代码原样返回
QString languageName(const QString& strCode);
// 20260929 ZJH 认不出的代码（手改注册表、老版本写的值）回落缺省 "zh"
QString normalized(const QString& strCode);
// 20260929 ZJH 装译文：zh 什么都不装（裁定 P6-h：保持今天的样子）；en 装 :/i18n/quartz_en.qm。
// 返回真 = 按要求装好了；装不上返回假、*pErr 说明（程序照常用中文跑，调用方记一笔日志）。再调一次会先卸掉上一次装的
bool install(const QString& strCode, QString* pErr);
// 20260929 ZJH 当前装的是哪种语言（install 成功之后；没调过 / 装失败是 "zh"）
QString current();
// 20260929 ZJH 卸掉装过的译文、回到中文（用例用：翻译器是进程级的，一条用例装了要卸，免得后面的用例看到英文）
void reset();

}

namespace quartz::ui {
// 20260930 ZJH P6g（裁定 P6-d）：插件给界面的显示串（参数标签 / 分组 / 提示 / 枚举文字 / 后缀 / 文件框过滤器、输出字段显示名 / 单位、检查项名 / 单位、叠加文字）
// 在**界面显示处**翻译：上下文 "Tools"，译文在 resources/i18n/tools_en.ts（scripts/i18n.py tools-update 从运行时导出 + 插件源码生成）。
// 没有译文（用户自己起的名字、带参数拼出来的句子）原样返回。**只用于显示**：检查项名当 SPC / 改限 / 记录的键时用原文
QString trTool(const QString& strSource);
// 20260930 ZJH P6g：输出字段显示名——核心在逐个检测区里给它接了「（逐个）」后缀（readerFieldsOf），拆开分别译再接回
QString trToolField(const QString& strDisplay);
}
