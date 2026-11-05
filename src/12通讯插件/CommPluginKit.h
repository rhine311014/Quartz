#pragma once
// 20261020 ZJH Q15c-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R2，取舍 C-b）：通讯插件的工具头。
// C++17、header-only、只用标准库（插件不链 Qt）：宿主给插件的配置、事件、查询结果全是 UTF-8 JSON，这里给一个够用的 JSON 读写，
// 外加宿主表的查询循环、日志、实例配置取值。插件可以不用它（边界仍然只是 CommAbi.h 的 C）；出厂插件（TCP 文本、事件记录）与脚手架生成的插件都用它
#include "CommAbi.h"

#include <charconv>       // 20261020 ZJH 数的读写不看区域设置
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <system_error>   // 20261020 ZJH std::errc
#include <string_view>
#include <utility>
#include <vector>

namespace quartz::commkit {

// ===========================================================================
// JSON 值
// ===========================================================================
// 20261020 ZJH 一个 JSON 值（只读树）。对象的成员按出现次序存（键与值两份平行数组）；数照原文留一份（结果行要原样输出）
class JsonValue {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };   // 20261020 ZJH 六种

    Type type() const { return m_eType; }  // 20261031 ZJH 这个值的类型
    bool isNull() const { return m_eType == Type::Null; }            // 20261031 ZJH 是不是 null
    bool isBool() const { return m_eType == Type::Bool; }            // 20261031 ZJH 是不是布尔
    bool isNumber() const { return m_eType == Type::Number; }        // 20261031 ZJH 是不是数
    bool isString() const { return m_eType == Type::String; }        // 20261031 ZJH 是不是字符串
    bool isArray() const { return m_eType == Type::Array; }          // 20261031 ZJH 是不是数组
    bool isObject() const { return m_eType == Type::Object; }        // 20261031 ZJH 是不是对象

    // 20261020 ZJH 取值：类型不对返回缺省
    bool toBool(bool bDef = false) const { return m_eType == Type::Bool ? m_bValue : bDef; }
    double toDouble(double dDef = 0.0) const { return m_eType == Type::Number ? m_dValue : dDef; }                  // 20261031 ZJH 浮点数：不是数返回缺省
    // 20261020 ZJH 整数：不是数、不是整数、超出 long long 都返回缺省
    long long toInt(long long nDef = 0) const {
        if (m_eType != Type::Number || !std::isfinite(m_dValue) || std::floor(m_dValue) != m_dValue) return nDef;   // 20261020 ZJH 不是整数
        if (m_dValue < -9.2e18 || m_dValue > 9.2e18) return nDef;                                                   // 20261020 ZJH 超范围
        return static_cast<long long>(m_dValue);  // 20261031 ZJH 整数值，已核过有限且在范围内
    }
    // 20261020 ZJH 字符串（不是字符串 = 空）
    const std::string& toStr() const { return m_eType == Type::String ? m_strText : emptyStr(); }
    // 20261020 ZJH 数的原文（如 "2.50"、"1e3"）；不是数 = 空
    const std::string& numberText() const { return m_eType == Type::Number ? m_strText : emptyStr(); }

    // 20261020 ZJH 数组 / 对象的元素个数（别的类型 = 0）
    size_t size() const { return (m_eType == Type::Array || m_eType == Type::Object) ? m_vecItems.size() : 0; }
    // 20261020 ZJH 第 i 个元素（越界 = null）
    const JsonValue& at(size_t i) const { return i < size() ? m_vecItems[i] : nullValue(); }
    // 20261020 ZJH 对象第 i 个成员的键（不是对象 / 越界 = 空）
    const std::string& keyAt(size_t i) const { return (m_eType == Type::Object && i < m_vecKeys.size()) ? m_vecKeys[i] : emptyStr(); }
    // 20261020 ZJH 对象的成员（没有 / 不是对象 = null）；同名键取最后一个（同 Qt 的 QJsonDocument）
    const JsonValue& operator[](std::string_view key) const {
        if (m_eType != Type::Object) return nullValue();  // 20261031 ZJH 不是对象：没有成员可取
        // 20261031 ZJH 从后往前找，同名键命中最后一个
        for (size_t i = m_vecKeys.size(); i > 0; --i) {
            if (m_vecKeys[i - 1] == key) return m_vecItems[i - 1];  // 20261031 ZJH 键相等：返回对应的值
        }
        return nullValue();  // 20261031 ZJH 没找到：返回共享的 null
    }
    // 20261031 ZJH 对象里有没有这个键（不是对象 = 没有）
    bool has(std::string_view key) const {
        if (m_eType != Type::Object) return false;  // 20261031 ZJH 不是对象：一律没有
        for (const std::string& k : m_vecKeys) {    // 20261031 ZJH 逐个比对键
            if (k == key) return true;              // 20261031 ZJH 找到即返回真
        }
        return false;  // 20261031 ZJH 没有这个键
    }

    // 20261020 ZJH 一个共享的 null（取不到时返回它的引用）
    static const JsonValue& nullValue() {
        static const JsonValue s_null;  // 20261031 ZJH 函数内静态，首次用到时构造，全程共享
        return s_null;                  // 20261031 ZJH 返回共享 null 的引用
    }

private:
    friend class JsonParser;  // 20261031 ZJH 解析器直接填私有成员
    // 20261031 ZJH 一个共享的空串（取不到字符串时返回它的引用）
    static const std::string& emptyStr() {
        static const std::string s_empty;          // 20261031 ZJH 函数内静态，全程共享
        return s_empty;       // 20261031 ZJH 返回共享空串的引用
    }
    Type                   m_eType = Type::Null;   // 20261020 ZJH 类型
    bool                   m_bValue = false;       // 20261020 ZJH 布尔
    double                 m_dValue = 0.0;         // 20261020 ZJH 数
    std::string            m_strText;              // 20261020 ZJH 字符串的内容 / 数的原文
    std::vector<std::string> m_vecKeys;            // 20261020 ZJH 对象的键（与 m_vecItems 平行）
    std::vector<JsonValue> m_vecItems;             // 20261020 ZJH 数组元素 / 对象的值
};

// ===========================================================================
// JSON 解析
// ===========================================================================
// 20261020 ZJH 严格的 RFC 8259 解析（不认注释、不认结尾逗号、字符串里不许裸控制字符）；深度上限防恶意嵌套把栈撑爆
class JsonParser {
public:
    // 20261020 ZJH 解析整段文字；坏了返回假、*pErr = 「第 n 个字节：原因」
    static bool parse(std::string_view sv, JsonValue* pOut, std::string* pErr = nullptr, int nMaxDepth = 64) {
        JsonParser p(sv, nMaxDepth);   // 20261020 ZJH 一次解析的状态
        JsonValue v;                   // 20261020 ZJH 结果
        p.skipWs();                    // 20261031 ZJH 跳过开头的空白
        if (!p.value(&v, 0)) return p.fail(pErr);  // 20261031 ZJH 读一个值，读不成就带原因返回假
        p.skipWs();                    // 20261031 ZJH 跳过末尾空白
        if (p.m_nPos != sv.size()) {   // 20261020 ZJH 后面还有东西
            p.m_strWhy = "trailing characters";    // 20261031 ZJH 值后面还有非空白：记原因
            return p.fail(pErr);                   // 20261031 ZJH 带位置与原因返回假
        }
        if (pOut) *pOut = std::move(v);            // 20261031 ZJH 调用方要结果才交出去
        return true;   // 20261020 ZJH 读成了
    }

private:
    // 20261031 ZJH 只在 parse 里构造：记住整段文字和嵌套上限
    JsonParser(std::string_view sv, int nMaxDepth) : m_sv(sv), m_nMaxDepth(nMaxDepth) {}

    // 20261031 ZJH 把「第几个字节：原因」写进 pErr，固定返回假
    bool fail(std::string* pErr) const {
        if (pErr) *pErr = "byte " + std::to_string(m_nPos) + ": " + m_strWhy;  // 20261031 ZJH 调用方要原因才写
        return false;  // 20261031 ZJH 解析失败
    }
    // 20261031 ZJH 记下失败原因，返回假（便于一句话 return）
    bool err(const char* szWhy) {
        m_strWhy = szWhy;  // 20261031 ZJH 原因留给 fail 拼
        return false;      // 20261031 ZJH 失败
    }
    // 20261031 ZJH 跳过 JSON 允许的四种空白：空格、制表、换行、回车
    void skipWs() {
        // 20261031 ZJH 读到非空白或文字末尾为止
        while (m_nPos < m_sv.size() && (m_sv[m_nPos] == ' ' || m_sv[m_nPos] == '\t' || m_sv[m_nPos] == '\n' || m_sv[m_nPos] == '\r')) ++m_nPos;
    }
    // 20261031 ZJH 核对一个字面量（true / false / null），对上就跳过它
    bool lit(std::string_view word) {
        if (m_sv.substr(m_nPos, word.size()) != word) return err("bad literal");  // 20261031 ZJH 不完全相同就是坏字面量
        m_nPos += word.size();  // 20261031 ZJH 前进到字面量之后
        return true;            // 20261031 ZJH 读成了
    }
    // 20261031 ZJH 读一个值：看第一个字符分派到对象、数组、字符串、字面量或数
    bool value(JsonValue* pOut, int nDepth) {
        if (nDepth > m_nMaxDepth) return err("nested too deep");   // 20261020 ZJH 深度上限
        if (m_nPos >= m_sv.size()) return err("unexpected end");   // 20261031 ZJH 已到末尾：缺值
        const char c = m_sv[m_nPos];   // 20261020 ZJH 看第一个字符分派
        if (c == '{') return object(pOut, nDepth);                 // 20261031 ZJH 对象
        if (c == '[') return array(pOut, nDepth);                  // 20261031 ZJH 数组
        if (c == '"') {                // 20261031 ZJH 字符串
            pOut->m_eType = JsonValue::Type::String;               // 20261031 ZJH 先把类型定为字符串
            return string(&pOut->m_strText);                       // 20261031 ZJH 内容读进本值的文字
        }
        if (c == 't') { pOut->m_eType = JsonValue::Type::Bool; pOut->m_bValue = true; return lit("true"); }  // 20261031 ZJH true
        if (c == 'f') { pOut->m_eType = JsonValue::Type::Bool; pOut->m_bValue = false; return lit("false"); }  // 20261031 ZJH false
        if (c == 'n') { pOut->m_eType = JsonValue::Type::Null; return lit("null"); }  // 20261031 ZJH null
        if (c == '-' || (c >= '0' && c <= '9')) return number(pOut);                  // 20261031 ZJH 负号或数字开头：数
        return err("unexpected character");  // 20261031 ZJH 别的字符都不是合法的值开头
    }
    // 20261031 ZJH 读一个对象，成员按出现次序存进键 / 值两个数组
    bool object(JsonValue* pOut, int nDepth) {
        pOut->m_eType = JsonValue::Type::Object;  // 20261031 ZJH 先定类型，空对象也是对象
        ++m_nPos;   // 20261020 ZJH 跳过 {
        skipWs();   // 20261031 ZJH 跳过左花括号后的空白
        if (m_nPos < m_sv.size() && m_sv[m_nPos] == '}') { ++m_nPos; return true; }   // 20261020 ZJH 空对象
        // 20261020 ZJH 循环读「"键": 值」，逗号分隔，直到 }
        for (;;) {
            skipWs();             // 20261031 ZJH 跳过成员前的空白
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] != '"') return err("expected key");  // 20261031 ZJH 成员必须以带引号的键开头
            std::string strKey;   // 20261020 ZJH 键
            if (!string(&strKey)) return false;  // 20261031 ZJH 读键，失败原因已在里面记好
            skipWs();             // 20261031 ZJH 键后空白
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] != ':') return err("expected ':'");  // 20261031 ZJH 键后必须是冒号
            ++m_nPos;      // 20261031 ZJH 跳过冒号
            skipWs();      // 20261031 ZJH 冒号后空白
            JsonValue v;   // 20261020 ZJH 值
            if (!value(&v, nDepth + 1)) return false;  // 20261031 ZJH 递归读值，深度加一
            pOut->m_vecKeys.push_back(std::move(strKey));  // 20261031 ZJH 键入表
            pOut->m_vecItems.push_back(std::move(v));      // 20261031 ZJH 值入表，与键平行
            skipWs();  // 20261031 ZJH 值后空白
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == ',') { ++m_nPos; continue; }   // 20261020 ZJH 还有
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == '}') { ++m_nPos; return true; }   // 20261020 ZJH 完
            return err("expected ',' or '}'");  // 20261031 ZJH 既不是逗号也不是右花括号：格式错
        }
    }
    // 20261031 ZJH 读一个数组，元素按次序存进值数组
    bool array(JsonValue* pOut, int nDepth) {
        pOut->m_eType = JsonValue::Type::Array;  // 20261031 ZJH 先定类型，空数组也是数组
        ++m_nPos;   // 20261020 ZJH 跳过 [
        skipWs();   // 20261031 ZJH 跳过左方括号后的空白
        if (m_nPos < m_sv.size() && m_sv[m_nPos] == ']') { ++m_nPos; return true; }   // 20261020 ZJH 空数组
        // 20261020 ZJH 循环读值，逗号分隔，直到 ]
        for (;;) {
            skipWs();      // 20261031 ZJH 跳过元素前的空白
            JsonValue v;   // 20261020 ZJH 一个元素
            if (!value(&v, nDepth + 1)) return false;  // 20261031 ZJH 递归读元素，深度加一
            pOut->m_vecItems.push_back(std::move(v));  // 20261031 ZJH 元素入表
            skipWs();      // 20261031 ZJH 元素后空白
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == ',') { ++m_nPos; continue; }  // 20261031 ZJH 逗号：还有下一个元素
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == ']') { ++m_nPos; return true; }  // 20261031 ZJH 右方括号：数组读完
            return err("expected ',' or ']'");  // 20261031 ZJH 既不是逗号也不是右方括号：格式错
        }
    }
    // 20261020 ZJH 4 位十六进制
    bool hex4(unsigned* pOut) {
        if (m_nPos + 4 > m_sv.size()) return err("short \\u escape");  // 20261031 ZJH 不足 4 个字符：转义被截断
        unsigned n = 0;   // 20261020 ZJH 结果
        for (int i = 0; i < 4; ++i) {  // 20261031 ZJH 读 4 位，每位 4 比特
            const char c = m_sv[m_nPos++];  // 20261031 ZJH 取一位并前进
            n <<= 4;                        // 20261031 ZJH 腾出低 4 位放这一位
            if (c >= '0' && c <= '9') n |= static_cast<unsigned>(c - '0');  // 20261031 ZJH 数字 0 到 9
            else if (c >= 'a' && c <= 'f') n |= static_cast<unsigned>(c - 'a' + 10);  // 20261031 ZJH 小写 a 到 f
            else if (c >= 'A' && c <= 'F') n |= static_cast<unsigned>(c - 'A' + 10);  // 20261031 ZJH 大写 A 到 F
            else return err("bad \\u escape");  // 20261031 ZJH 别的字符：坏转义
        }
        *pOut = n;  // 20261031 ZJH 交出码点
        return true;  // 20261031 ZJH 读成了
    }
    // 20261020 ZJH 一个码点写成 UTF-8
    static void putUtf8(std::string* p, unsigned cp) {
        if (cp < 0x80) p->push_back(static_cast<char>(cp));  // 20261031 ZJH ASCII：一个字节
        else if (cp < 0x800) {  // 20261031 ZJH 两字节编码
            p->push_back(static_cast<char>(0xC0 | (cp >> 6)));  // 20261031 ZJH 首字节：110 加高 5 位
            p->push_back(static_cast<char>(0x80 | (cp & 0x3F)));  // 20261031 ZJH 续字节：10 加低 6 位
        } else if (cp < 0x10000) {  // 20261031 ZJH 三字节编码
            p->push_back(static_cast<char>(0xE0 | (cp >> 12)));   // 20261031 ZJH 首字节：1110 加高 4 位
            p->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));  // 20261031 ZJH 续字节：中间 6 位
            p->push_back(static_cast<char>(0x80 | (cp & 0x3F)));         // 20261031 ZJH 续字节：低 6 位
        } else {  // 20261031 ZJH 四字节编码（辅助平面）
            p->push_back(static_cast<char>(0xF0 | (cp >> 18)));          // 20261031 ZJH 首字节：11110 加高 3 位
            p->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));  // 20261031 ZJH 续字节：第 2 组 6 位
            p->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));   // 20261031 ZJH 续字节：第 3 组 6 位
            p->push_back(static_cast<char>(0x80 | (cp & 0x3F)));          // 20261031 ZJH 续字节：低 6 位
        }
    }
    // 20261031 ZJH 读一个带引号的字符串，处理转义，结果写进 pOut
    bool string(std::string* pOut) {
        ++m_nPos;   // 20261020 ZJH 跳过开头的 "
        // 20261020 ZJH 逐字节读到结尾的 "；UTF-8 多字节原样拷
        while (m_nPos < m_sv.size()) {
            const char c = m_sv[m_nPos++];  // 20261031 ZJH 取一个字节并前进
            if (c == '"') return true;   // 20261020 ZJH 完
            if (static_cast<unsigned char>(c) < 0x20) return err("control character in string");  // 20261031 ZJH RFC 8259 不许字符串里有裸控制字符
            if (c != '\\') { pOut->push_back(c); continue; }  // 20261031 ZJH 普通字节原样拷，接着读
            if (m_nPos >= m_sv.size()) return err("unexpected end");  // 20261031 ZJH 反斜杠后已到末尾：转义不完整
            const char e = m_sv[m_nPos++];   // 20261020 ZJH 转义
            switch (e) {                     // 20261031 ZJH 按转义字母换成对应字符
                case '"': pOut->push_back('"'); break;                // 20261031 ZJH 双引号
                case '\\': pOut->push_back('\\'); break;              // 20261031 ZJH 反斜杠
                case '/': pOut->push_back('/'); break;                // 20261031 ZJH 斜杠
                case 'b': pOut->push_back('\b'); break;               // 20261031 ZJH 退格
                case 'f': pOut->push_back('\f'); break;               // 20261031 ZJH 换页
                case 'n': pOut->push_back('\n'); break;               // 20261031 ZJH 换行
                case 'r': pOut->push_back('\r'); break;               // 20261031 ZJH 回车
                case 't': pOut->push_back('\t'); break;               // 20261031 ZJH 制表
                case 'u': {            // 20261031 ZJH Unicode 码点转义
                    unsigned cp = 0;   // 20261020 ZJH 码点
                    if (!hex4(&cp)) return false;                     // 20261031 ZJH 读 4 位十六进制，失败原因已记好
                    // 20261020 ZJH 高代理：后面必须跟一个 \u 低代理，合成一个码点
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (m_nPos + 1 >= m_sv.size() || m_sv[m_nPos] != '\\' || m_sv[m_nPos + 1] != 'u') return err("lone high surrogate");  // 20261031 ZJH 高代理后面不是反斜杠 u：孤立高代理
                        m_nPos += 2;  // 20261031 ZJH 跳过反斜杠和 u
                        unsigned lo = 0;  // 20261031 ZJH 低代理的值
                        if (!hex4(&lo)) return false;  // 20261031 ZJH 读低代理的 4 位十六进制
                        if (lo < 0xDC00 || lo > 0xDFFF) return err("bad low surrogate");  // 20261031 ZJH 不在低代理区：错
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);             // 20261031 ZJH 高低代理合成辅助平面码点
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {  // 20261031 ZJH 单独出现的低代理
                        return err("lone low surrogate");  // 20261031 ZJH 孤立低代理不合法
                    }
                    putUtf8(pOut, cp);                     // 20261031 ZJH 码点写成 UTF-8 追加到结果
                    break;
                }
                default: return err("bad escape");         // 20261031 ZJH 不认识的转义字母
            }
        }
        return err("unterminated string");                 // 20261031 ZJH 读到末尾也没碰到结尾引号
    }
    // 20261031 ZJH 读一个数：按 JSON 语法核过，原文留一份，再换成 double
    bool number(JsonValue* pOut) {
        const size_t nStart = m_nPos;   // 20261020 ZJH 原文开头
        if (m_sv[m_nPos] == '-') ++m_nPos;  // 20261031 ZJH 可选的负号
        // 20261020 ZJH 整数部分：0 或 1-9 开头的一串
        if (m_nPos >= m_sv.size()) return err("bad number");
        if (m_sv[m_nPos] == '0') ++m_nPos;  // 20261031 ZJH 单个 0（JSON 不许前导零）
        // 20261031 ZJH 1-9 开头：读完后面的一串数字
        else if (m_sv[m_nPos] >= '1' && m_sv[m_nPos] <= '9') { while (m_nPos < m_sv.size() && m_sv[m_nPos] >= '0' && m_sv[m_nPos] <= '9') ++m_nPos; }
        else return err("bad number");      // 20261031 ZJH 别的字符：不是数
        // 20261020 ZJH 小数部分
        if (m_nPos < m_sv.size() && m_sv[m_nPos] == '.') {
            ++m_nPos;                       // 20261031 ZJH 跳过小数点
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] < '0' || m_sv[m_nPos] > '9') return err("bad number");  // 20261031 ZJH 小数点后至少一位数字
            while (m_nPos < m_sv.size() && m_sv[m_nPos] >= '0' && m_sv[m_nPos] <= '9') ++m_nPos;              // 20261031 ZJH 读完小数位
        }
        // 20261020 ZJH 指数部分
        if (m_nPos < m_sv.size() && (m_sv[m_nPos] == 'e' || m_sv[m_nPos] == 'E')) {
            ++m_nPos;  // 20261031 ZJH 跳过 e 或 E
            if (m_nPos < m_sv.size() && (m_sv[m_nPos] == '+' || m_sv[m_nPos] == '-')) ++m_nPos;  // 20261031 ZJH 可选的指数符号
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] < '0' || m_sv[m_nPos] > '9') return err("bad number");  // 20261031 ZJH 指数至少一位数字
            while (m_nPos < m_sv.size() && m_sv[m_nPos] >= '0' && m_sv[m_nPos] <= '9') ++m_nPos;              // 20261031 ZJH 读完指数位
        }
        pOut->m_eType = JsonValue::Type::Number;  // 20261031 ZJH 定类型为数
        pOut->m_strText.assign(m_sv.substr(nStart, m_nPos - nStart));  // 20261031 ZJH 留原文，结果行要原样输出
        // 20261020 ZJH from_chars 不看区域设置（strtod 会：宿主进程哪天设了逗号小数点的区域就读错）；语法已核过
        const char* pBegin = pOut->m_strText.data();
        const auto res = std::from_chars(pBegin, pBegin + pOut->m_strText.size(), pOut->m_dValue);  // 20261031 ZJH 按原文换成 double
        // 20261020 ZJH 超范围（1e999 / 1e-999）：from_chars 不写结果，交给 strtod 给 ±HUGE_VAL 或 0
        if (res.ec == std::errc::result_out_of_range) pOut->m_dValue = std::strtod(pOut->m_strText.c_str(), nullptr);
        return true;                // 20261031 ZJH 读成了
    }

    std::string_view m_sv;          // 20261020 ZJH 整段文字
    size_t           m_nPos = 0;    // 20261020 ZJH 读到哪
    int              m_nMaxDepth;   // 20261020 ZJH 嵌套上限
    std::string      m_strWhy;      // 20261020 ZJH 坏的原因
};

// 20261020 ZJH 简写：解析整段
inline bool parseJson(std::string_view sv, JsonValue* pOut, std::string* pErr = nullptr) {
    return JsonParser::parse(sv, pOut, pErr);  // 20261031 ZJH 用缺省的嵌套上限 64
}

// ===========================================================================
// JSON 写
// ===========================================================================
// 20261020 ZJH 字符串加引号并转义（" \ 与控制字符；非 ASCII 的 UTF-8 原样）
inline std::string jsonQuote(std::string_view s) {
    std::string out;   // 20261020 ZJH 结果
    out.reserve(s.size() + 2);  // 20261031 ZJH 预留引号两字节
    out.push_back('"');         // 20261031 ZJH 开头引号
    for (const char c : s) {    // 20261031 ZJH 逐字节转义
        switch (c) {            // 20261031 ZJH 只转义必须转义的字符
            case '"': out += "\\\""; break;  // 20261031 ZJH 双引号
            case '\\': out += "\\\\"; break;  // 20261031 ZJH 反斜杠
            case '\n': out += "\\n"; break;   // 20261031 ZJH 换行
            case '\r': out += "\\r"; break;   // 20261031 ZJH 回车
            case '\t': out += "\\t"; break;   // 20261031 ZJH 制表
            default:  // 20261031 ZJH 其余字节
                if (static_cast<unsigned char>(c) < 0x20) {   // 20261020 ZJH 别的控制字符写 \u00XX
                    char sz[8];               // 20261031 ZJH 放「反斜杠 u 00XX」加结尾 0
                    std::snprintf(sz, sizeof(sz), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));  // 20261031 ZJH 按 4 位十六进制写控制字符
                    out += sz;                // 20261031 ZJH 追加到结果
                } else {                      // 20261031 ZJH 普通字节（含 UTF-8 多字节）
                    out.push_back(c);         // 20261031 ZJH 原样追加
                }
        }
    }
    out.push_back('"');  // 20261031 ZJH 结尾引号
    return out;          // 20261031 ZJH 返回带引号的转义串
}

// 20261020 ZJH 拼一个 JSON 对象（按调用次序写成员）：JsonObjectWriter w; w.str("a", "x").num("b", 3); w.text()
class JsonObjectWriter {
public:
    JsonObjectWriter& str(std::string_view key, std::string_view val) { return raw(key, jsonQuote(val)); }  // 20261031 ZJH 写一个字符串成员（自动转义）
    JsonObjectWriter& num(std::string_view key, long long n) { return raw(key, std::to_string(n)); }        // 20261031 ZJH 写一个整数成员
    // 20261031 ZJH 写一个浮点成员
    JsonObjectWriter& real(std::string_view key, double d) {
        if (!std::isfinite(d)) return raw(key, "null");   // 20261020 ZJH JSON 没有 inf / nan
        char sz[32];   // 20261020 ZJH to_chars 给最短的往返写法、不看区域设置
        const auto res = std::to_chars(sz, sz + sizeof(sz), d);  // 20261031 ZJH 写进 sz，res.ptr 指到写完的位置
        return raw(key, std::string_view(sz, static_cast<size_t>(res.ptr - sz)));  // 20261031 ZJH 按实际长度放进去
    }
    JsonObjectWriter& boolean(std::string_view key, bool b) { return raw(key, b ? "true" : "false"); }  // 20261031 ZJH 写一个布尔成员
    // 20261020 ZJH 原样放一段已经是 JSON 的文字（数组、嵌套对象）
    JsonObjectWriter& raw(std::string_view key, std::string_view json) {
        if (!m_str.empty()) m_str.push_back(',');  // 20261031 ZJH 不是第一个成员就先写逗号
        m_str += jsonQuote(key);                   // 20261031 ZJH 键加引号转义
        m_str.push_back(':');                      // 20261031 ZJH 键值分隔
        m_str.append(json.data(), json.size());    // 20261031 ZJH 值原样追加
        return *this;  // 20261031 ZJH 返回自己，便于连写
    }
    std::string text() const { return "{" + m_str + "}"; }  // 20261031 ZJH 加上外层花括号成完整对象文字

private:
    std::string m_str;   // 20261020 ZJH 已写的成员（不含花括号）
};

// 20261020 ZJH Q15d：把一个 JSON 值写回文字（成员按次序、数照原文、字符串转义）；nIndent 0 = 紧凑，> 0 = 每层缩进 nIndent 个空格（MERLIC 的 JSON indentation level）
inline void jsonDumpTo(const JsonValue& v, int nIndent, int nLevel, std::string* pOut) {
    switch (v.type()) {  // 20261031 ZJH 标量直接写完返回，容器往下走
        case JsonValue::Type::Null: *pOut += "null"; return;  // 20261031 ZJH null
        case JsonValue::Type::Bool: *pOut += v.toBool() ? "true" : "false"; return;  // 20261031 ZJH 布尔
        case JsonValue::Type::Number: *pOut += v.numberText(); return;               // 20261031 ZJH 数照原文
        case JsonValue::Type::String: *pOut += jsonQuote(v.toStr()); return;         // 20261031 ZJH 字符串加引号转义
        case JsonValue::Type::Array:     // 20261031 ZJH 数组：落到下面统一处理
        case JsonValue::Type::Object: break;  // 20261031 ZJH 对象：落到下面统一处理
    }
    const bool bObject = v.isObject();   // 20261020 ZJH 对象还是数组
    if (v.size() == 0) {                 // 20261020 ZJH 空的写在一行
        *pOut += bObject ? "{}" : "[]";  // 20261031 ZJH 空对象或空数组
        return;  // 20261031 ZJH 空容器写完
    }
    pOut->push_back(bObject ? '{' : '[');  // 20261031 ZJH 开括号
    for (size_t i = 0; i < v.size(); ++i) {  // 20261031 ZJH 逐个写元素 / 成员
        if (i) pOut->push_back(',');         // 20261031 ZJH 第二个起前置逗号
        if (nIndent > 0) {   // 20261020 ZJH 换行 + 下一层的缩进
            pOut->push_back('\n');           // 20261031 ZJH 换行
            pOut->append(static_cast<size_t>((nLevel + 1) * nIndent), ' ');  // 20261031 ZJH 缩进到下一层
        }
        if (bObject) {                       // 20261031 ZJH 对象要先写键
            *pOut += jsonQuote(v.keyAt(i));  // 20261031 ZJH 键加引号
            *pOut += nIndent > 0 ? ": " : ":";  // 20261031 ZJH 有缩进时冒号后留一个空格
        }
        jsonDumpTo(v.at(i), nIndent, nLevel + 1, pOut);  // 20261031 ZJH 递归写值，层数加一
    }
    if (nIndent > 0) {   // 20261020 ZJH 收尾：换行 + 本层的缩进
        pOut->push_back('\n');  // 20261031 ZJH 换行
        pOut->append(static_cast<size_t>(nLevel * nIndent), ' ');  // 20261031 ZJH 缩进回本层
    }
    pOut->push_back(bObject ? '}' : ']');  // 20261031 ZJH 闭括号
}
// 20261031 ZJH 把一个 JSON 值写成文字，nIndent 0 为紧凑
inline std::string jsonDump(const JsonValue& v, int nIndent = 0) {
    std::string strOut;   // 20261020 ZJH 结果
    jsonDumpTo(v, nIndent < 0 ? 0 : nIndent, 0, &strOut);   // 20261020 ZJH 负的缩进当紧凑
    return strOut;        // 20261031 ZJH 返回写好的文字
}

// ===========================================================================
// 宿主表
// ===========================================================================
// 20261020 ZJH 查询类的循环（CommAbi.h：返回需要的字节数，放不下只写结尾 0）：按返回值开够了再调，直到放得下；查不到 = 空
template <class Fn>
std::string hostQuery(Fn fn) {
    std::string buf(1024, '\0');   // 20261020 ZJH 先开 1 KiB
    // 20261020 ZJH 最多试 8 次（两次调用之间内容会变长；一直变长就算了）
    for (int i = 0; i < 8; ++i) {
        const int nNeed = fn(buf.data(), static_cast<int>(buf.size()));             // 20261031 ZJH 调一次查询，返回需要的字节数
        if (nNeed <= 0) return std::string();                                       // 20261020 ZJH 查不到
        if (nNeed <= static_cast<int>(buf.size())) return std::string(buf.c_str());   // 20261020 ZJH 放下了
        buf.assign(static_cast<size_t>(nNeed) + 256, '\0');                          // 20261020 ZJH 开够（多给一点余量）
    }
    return std::string();  // 20261031 ZJH 试满 8 次还放不下：当查不到
}
// 20261031 ZJH 取状态快照 JSON
inline std::string hostStatus(const QuartzCommHostApi* p) {
    return hostQuery([p](char* pOut, int n) { return p->getStatus(p->pCtx, pOut, n); });  // 20261031 ZJH 交给查询循环取 getStatus
}
// 20261031 ZJH 取配方列表 JSON
inline std::string hostRecipes(const QuartzCommHostApi* p) {
    return hostQuery([p](char* pOut, int n) { return p->getRecipes(p->pCtx, pOut, n); });  // 20261031 ZJH 交给查询循环取 getRecipes
}
// 20261020 ZJH Q15g（ABI 1.2）：结果区清单 [{name, type, slot}]（只有按 1.2 编的插件能用：宿主表才有 getLayout）
inline std::string hostLayout(const QuartzCommHostApi* p) {
    return hostQuery([p](char* pOut, int n) { return p->getLayout(p->pCtx, pOut, n); });  // 20261031 ZJH 交给查询循环取 getLayout
}
// 20261031 ZJH 按结果号取一条结果（0 = 最近一条）
inline std::string hostResult(const QuartzCommHostApi* p, unsigned nResultId) {
    return hostQuery([p, nResultId](char* pOut, int n) { return p->getResult(p->pCtx, nResultId, pOut, n); });  // 20261031 ZJH 交给查询循环取 getResult
}
// 20261031 ZJH 取最近 nMax 条结果（JSON 数组）
inline std::string hostResults(const QuartzCommHostApi* p, int nMax) {
    return hostQuery([p, nMax](char* pOut, int n) { return p->getResults(p->pCtx, nMax, pOut, n); });           // 20261031 ZJH 交给查询循环取 getResults
}
// 20261020 ZJH 写实例日志（级别 QUARTZ_COMM_LOG_*）
inline void hostLog(const QuartzCommHostApi* p, int nLevel, const std::string& strText) {
    if (p && p->log) p->log(p->pCtx, nLevel, strText.c_str());  // 20261031 ZJH 宿主表或 log 为空时静默不写
}

// 20261020 ZJH Q15d 评审 A-M7：是不是合法 UTF-8（宿主的 JSON 只收 UTF-8；对端发来的原文拼进 JSON 之前先核，GBK 现场常见）。
// 不许孤立续字节、截断、过长编码、代理区、超出 U+10FFFF
inline bool isValidUtf8(std::string_view s) {
    size_t i = 0;               // 20261031 ZJH 当前字节下标
    while (i < s.size()) {      // 20261031 ZJH 逐个字符核
        const unsigned char c = static_cast<unsigned char>(s[i]);  // 20261031 ZJH 首字节
        int nMore = 0;          // 20261020 ZJH 后续字节数
        unsigned cpMin = 0;     // 20261020 ZJH 这个长度最小的码点（防过长编码）
        if (c < 0x80) { ++i; continue; }  // 20261031 ZJH ASCII：单字节，直接下一个
        if ((c & 0xE0) == 0xC0) { nMore = 1; cpMin = 0x80; }  // 20261031 ZJH 110 开头：两字节
        else if ((c & 0xF0) == 0xE0) { nMore = 2; cpMin = 0x800; }      // 20261031 ZJH 1110 开头：三字节
        else if ((c & 0xF8) == 0xF0) { nMore = 3; cpMin = 0x10000; }    // 20261031 ZJH 11110 开头：四字节
        else return false;  // 20261031 ZJH 孤立续字节或非法首字节
        if (i + static_cast<size_t>(nMore) >= s.size()) return false;   // 20261020 ZJH 截断（后续字节不够）
        unsigned cp = c & (0x3F >> nMore);  // 20261031 ZJH 首字节里属于码点的位
        for (int k = 1; k <= nMore; ++k) {  // 20261031 ZJH 逐个核续字节并拼码点
            const unsigned char cc = static_cast<unsigned char>(s[i + static_cast<size_t>(k)]);  // 20261031 ZJH 第 k 个续字节
            if ((cc & 0xC0) != 0x80) return false;  // 20261031 ZJH 续字节必须是 10 开头
            cp = (cp << 6) | (cc & 0x3F);           // 20261031 ZJH 拼上这 6 位
        }
        if (cp < cpMin || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;   // 20261020 ZJH 过长编码 / 超范围 / 代理区
        i += static_cast<size_t>(nMore) + 1;        // 20261031 ZJH 跳到下一个字符
    }
    return true;  // 20261031 ZJH 全部合法
}

// 20261020 ZJH 事件类型 → 名字（日志、示例用；认不出 = "Unknown"）
inline const char* eventName(int nType) {
    switch (nType) {  // 20261031 ZJH 按事件类型取名
        case QUARTZ_COMM_EVENT_STATE_CHANGED: return "StateChanged";  // 20261031 ZJH 状态变了
        case QUARTZ_COMM_EVENT_READY: return "Ready";                 // 20261031 ZJH 进就绪
        case QUARTZ_COMM_EVENT_RECIPE_PREPARED: return "RecipePrepared";  // 20261031 ZJH 配方已准备
        case QUARTZ_COMM_EVENT_RECIPE_UNPREPARED: return "RecipeUnprepared";  // 20261031 ZJH 配方已撤
        case QUARTZ_COMM_EVENT_JOB_STARTED: return "JobStarted";              // 20261031 ZJH 作业开始
        case QUARTZ_COMM_EVENT_RESULT_READY: return "ResultReady";            // 20261031 ZJH 结果出来了
        case QUARTZ_COMM_EVENT_ERROR: return "Error";                      // 20261031 ZJH 出错
        case QUARTZ_COMM_EVENT_ACTION_DONE: return "ActionDone";           // 20261031 ZJH 自己发的动作做完了
        case QUARTZ_COMM_EVENT_SHUTDOWN: return "Shutdown";                // 20261031 ZJH 宿主要停实例
        case QUARTZ_COMM_EVENT_RECIPES_CHANGED: return "RecipesChanged";   // 20261020 ZJH Q15d
        case QUARTZ_COMM_EVENT_LAYOUT_CHANGED: return "LayoutChanged";     // 20261020 ZJH Q15g（ABI 1.2；评审 B-I6）
        default: return "Unknown";  // 20261031 ZJH 认不出的类型（例如更新的宿主追加的）
    }
}

// ===========================================================================
// 实例配置（start / validate 收到的那一份）
// ===========================================================================
// 20261020 ZJH {"id", "name", "access", "logLevel", "params": {…}}
struct InstanceConfig {
    long long   nId = 0;              // 20261020 ZJH 实例编号
    std::string strName;              // 20261020 ZJH 实例名
    std::string strAccess;            // 20261020 ZJH 授予的访问等级：monitor / control / both
    std::string strLogLevel;          // 20261020 ZJH 日志级别：debug / info / warning / error
    JsonValue   objParams;            // 20261020 ZJH 插件参数（已按声明收拾：声明过的键都在、类型都对）
    // 20261020 ZJH 取参数（缺 / 类型不对 = 缺省）
    std::string paramStr(std::string_view key, const std::string& strDef = std::string()) const {
        const JsonValue& v = objParams[key];  // 20261031 ZJH 按键取参数值
        return v.isString() ? v.toStr() : strDef;  // 20261031 ZJH 是字符串才用，否则给缺省
    }
    long long paramInt(std::string_view key, long long nDef = 0) const { return objParams[key].toInt(nDef); }  // 20261031 ZJH 取整数参数
    double paramReal(std::string_view key, double dDef = 0.0) const { return objParams[key].toDouble(dDef); }  // 20261031 ZJH 取浮点参数
    bool paramBool(std::string_view key, bool bDef = false) const { return objParams[key].toBool(bDef); }      // 20261031 ZJH 取布尔参数
};

// 20261020 ZJH 读实例配置；坏了返回假 + 原因
inline bool parseInstanceConfig(const char* szConfig, InstanceConfig* pOut, std::string* pErr = nullptr) {
    JsonValue root;   // 20261020 ZJH 整份
    if (!parseJson(szConfig ? std::string_view(szConfig) : std::string_view(), &root, pErr)) return false;  // 20261031 ZJH 解析整份配置，空指针当空串（会报错）
    if (!root.isObject()) {  // 20261031 ZJH 顶层必须是对象
        if (pErr) *pErr = "config is not an object";  // 20261031 ZJH 记原因
        return false;        // 20261031 ZJH 不是对象：读失败
    }
    pOut->nId = root["id"].toInt(0);                  // 20261031 ZJH 实例编号
    pOut->strName = root["name"].toStr();             // 20261031 ZJH 实例名
    pOut->strAccess = root["access"].toStr();         // 20261031 ZJH 授予的访问等级
    pOut->strLogLevel = root["logLevel"].toStr();     // 20261031 ZJH 日志级别
    pOut->objParams = root["params"];                 // 20261031 ZJH 插件参数对象
    return true;   // 20261020 ZJH 读成了
}

}   // namespace quartz::commkit
