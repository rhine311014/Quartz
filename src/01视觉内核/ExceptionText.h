#pragma once
// 20260929 ZJH 规范审查 P0-6：把「正在处理的异常」说成一句人话，认得 HALCON。
// HALCON 的 HException **不派生自 std::exception**（halconcpp/HException.h:30）。兜底处只写
// catch (const std::exception&) + catch (...) 时，节点里漏出来的 HALCON 异常只剩一句「non-std exception」，
// 错误码与算子名全丢，现场无从查因。凡是「接住一切」的兜底都应经这里取文本：
//   · 视觉层与其上各层（FlowEngine / PluginHost / LocalFlowRunner / 宿主接口）直接调；
//   · 底座不认识 HALCON，由组合根把 describeException 注入 CrashGuard::setExceptionDescriber
#include <QString>
#include <exception>
#include <functional>

namespace quartz::vision {

// 20260929 ZJH 描述一个异常对象：
//   HException → 原文（自带 #错误码；万一原文里没有就补上）+「（算子 xxx）」；std::exception → what()；其余说未知。
// 本函数自己绝不抛（崩溃处理器与析构路径都会调它）
QString describeException(const std::exception_ptr& p) noexcept;

// 20260929 ZJH 描述当前正在处理的异常。只能在 catch 块里调（内部取 std::current_exception）
QString describeCurrentException() noexcept;

// 20260929 ZJH 规范审查 P0-5：最后一道网的通用形态——跑一段可能抛的代码，接住一切、交回描述，自己绝不抛。
// 给 QApplication::notify 的覆写用：事件处理里漏出的异常穿过 Qt 事件循环是未定义行为，界面与产线同一进程会一起停。
// fn 正常返回：*pResult = 它的返回值，本函数返回 true；fn 抛了：本函数返回 false，*pErr = describeCurrentException()
bool invokeGuarded(const std::function<bool()>& fn, bool* pResult, QString* pErr) noexcept;

}   // namespace quartz::vision
