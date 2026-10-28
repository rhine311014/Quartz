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

    Type type() const { return m_eType; }
    bool isNull() const { return m_eType == Type::Null; }
    bool isBool() const { return m_eType == Type::Bool; }
    bool isNumber() const { return m_eType == Type::Number; }
    bool isString() const { return m_eType == Type::String; }
    bool isArray() const { return m_eType == Type::Array; }
    bool isObject() const { return m_eType == Type::Object; }

    // 20261020 ZJH 取值：类型不对返回缺省
    bool toBool(bool bDef = false) const { return m_eType == Type::Bool ? m_bValue : bDef; }
    double toDouble(double dDef = 0.0) const { return m_eType == Type::Number ? m_dValue : dDef; }
    // 20261020 ZJH 整数：不是数、不是整数、超出 long long 都返回缺省
    long long toInt(long long nDef = 0) const {
        if (m_eType != Type::Number || !std::isfinite(m_dValue) || std::floor(m_dValue) != m_dValue) return nDef;   // 20261020 ZJH 不是整数
        if (m_dValue < -9.2e18 || m_dValue > 9.2e18) return nDef;                                                   // 20261020 ZJH 超范围
        return static_cast<long long>(m_dValue);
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
        if (m_eType != Type::Object) return nullValue();
        for (size_t i = m_vecKeys.size(); i > 0; --i) {
            if (m_vecKeys[i - 1] == key) return m_vecItems[i - 1];
        }
        return nullValue();
    }
    bool has(std::string_view key) const {
        if (m_eType != Type::Object) return false;
        for (const std::string& k : m_vecKeys) {
            if (k == key) return true;
        }
        return false;
    }

    // 20261020 ZJH 一个共享的 null（取不到时返回它的引用）
    static const JsonValue& nullValue() {
        static const JsonValue s_null;
        return s_null;
    }

private:
    friend class JsonParser;
    static const std::string& emptyStr() {
        static const std::string s_empty;
        return s_empty;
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
        p.skipWs();
        if (!p.value(&v, 0)) return p.fail(pErr);
        p.skipWs();
        if (p.m_nPos != sv.size()) {   // 20261020 ZJH 后面还有东西
            p.m_strWhy = "trailing characters";
            return p.fail(pErr);
        }
        if (pOut) *pOut = std::move(v);
        return true;   // 20261020 ZJH 读成了
    }

private:
    JsonParser(std::string_view sv, int nMaxDepth) : m_sv(sv), m_nMaxDepth(nMaxDepth) {}

    bool fail(std::string* pErr) const {
        if (pErr) *pErr = "byte " + std::to_string(m_nPos) + ": " + m_strWhy;
        return false;
    }
    bool err(const char* szWhy) {
        m_strWhy = szWhy;
        return false;
    }
    void skipWs() {
        while (m_nPos < m_sv.size() && (m_sv[m_nPos] == ' ' || m_sv[m_nPos] == '\t' || m_sv[m_nPos] == '\n' || m_sv[m_nPos] == '\r')) ++m_nPos;
    }
    bool lit(std::string_view word) {
        if (m_sv.substr(m_nPos, word.size()) != word) return err("bad literal");
        m_nPos += word.size();
        return true;
    }
    bool value(JsonValue* pOut, int nDepth) {
        if (nDepth > m_nMaxDepth) return err("nested too deep");   // 20261020 ZJH 深度上限
        if (m_nPos >= m_sv.size()) return err("unexpected end");
        const char c = m_sv[m_nPos];   // 20261020 ZJH 看第一个字符分派
        if (c == '{') return object(pOut, nDepth);
        if (c == '[') return array(pOut, nDepth);
        if (c == '"') {
            pOut->m_eType = JsonValue::Type::String;
            return string(&pOut->m_strText);
        }
        if (c == 't') { pOut->m_eType = JsonValue::Type::Bool; pOut->m_bValue = true; return lit("true"); }
        if (c == 'f') { pOut->m_eType = JsonValue::Type::Bool; pOut->m_bValue = false; return lit("false"); }
        if (c == 'n') { pOut->m_eType = JsonValue::Type::Null; return lit("null"); }
        if (c == '-' || (c >= '0' && c <= '9')) return number(pOut);
        return err("unexpected character");
    }
    bool object(JsonValue* pOut, int nDepth) {
        pOut->m_eType = JsonValue::Type::Object;
        ++m_nPos;   // 20261020 ZJH 跳过 {
        skipWs();
        if (m_nPos < m_sv.size() && m_sv[m_nPos] == '}') { ++m_nPos; return true; }   // 20261020 ZJH 空对象
        // 20261020 ZJH 循环读「"键": 值」，逗号分隔，直到 }
        for (;;) {
            skipWs();
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] != '"') return err("expected key");
            std::string strKey;   // 20261020 ZJH 键
            if (!string(&strKey)) return false;
            skipWs();
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] != ':') return err("expected ':'");
            ++m_nPos;
            skipWs();
            JsonValue v;   // 20261020 ZJH 值
            if (!value(&v, nDepth + 1)) return false;
            pOut->m_vecKeys.push_back(std::move(strKey));
            pOut->m_vecItems.push_back(std::move(v));
            skipWs();
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == ',') { ++m_nPos; continue; }   // 20261020 ZJH 还有
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == '}') { ++m_nPos; return true; }   // 20261020 ZJH 完
            return err("expected ',' or '}'");
        }
    }
    bool array(JsonValue* pOut, int nDepth) {
        pOut->m_eType = JsonValue::Type::Array;
        ++m_nPos;   // 20261020 ZJH 跳过 [
        skipWs();
        if (m_nPos < m_sv.size() && m_sv[m_nPos] == ']') { ++m_nPos; return true; }   // 20261020 ZJH 空数组
        // 20261020 ZJH 循环读值，逗号分隔，直到 ]
        for (;;) {
            skipWs();
            JsonValue v;   // 20261020 ZJH 一个元素
            if (!value(&v, nDepth + 1)) return false;
            pOut->m_vecItems.push_back(std::move(v));
            skipWs();
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == ',') { ++m_nPos; continue; }
            if (m_nPos < m_sv.size() && m_sv[m_nPos] == ']') { ++m_nPos; return true; }
            return err("expected ',' or ']'");
        }
    }
    // 20261020 ZJH 4 位十六进制
    bool hex4(unsigned* pOut) {
        if (m_nPos + 4 > m_sv.size()) return err("short \\u escape");
        unsigned n = 0;   // 20261020 ZJH 结果
        for (int i = 0; i < 4; ++i) {
            const char c = m_sv[m_nPos++];
            n <<= 4;
            if (c >= '0' && c <= '9') n |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') n |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') n |= static_cast<unsigned>(c - 'A' + 10);
            else return err("bad \\u escape");
        }
        *pOut = n;
        return true;
    }
    // 20261020 ZJH 一个码点写成 UTF-8
    static void putUtf8(std::string* p, unsigned cp) {
        if (cp < 0x80) p->push_back(static_cast<char>(cp));
        else if (cp < 0x800) {
            p->push_back(static_cast<char>(0xC0 | (cp >> 6)));
            p->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            p->push_back(static_cast<char>(0xE0 | (cp >> 12)));
            p->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            p->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            p->push_back(static_cast<char>(0xF0 | (cp >> 18)));
            p->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            p->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            p->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    bool string(std::string* pOut) {
        ++m_nPos;   // 20261020 ZJH 跳过开头的 "
        // 20261020 ZJH 逐字节读到结尾的 "；UTF-8 多字节原样拷
        while (m_nPos < m_sv.size()) {
            const char c = m_sv[m_nPos++];
            if (c == '"') return true;   // 20261020 ZJH 完
            if (static_cast<unsigned char>(c) < 0x20) return err("control character in string");
            if (c != '\\') { pOut->push_back(c); continue; }
            if (m_nPos >= m_sv.size()) return err("unexpected end");
            const char e = m_sv[m_nPos++];   // 20261020 ZJH 转义
            switch (e) {
                case '"': pOut->push_back('"'); break;
                case '\\': pOut->push_back('\\'); break;
                case '/': pOut->push_back('/'); break;
                case 'b': pOut->push_back('\b'); break;
                case 'f': pOut->push_back('\f'); break;
                case 'n': pOut->push_back('\n'); break;
                case 'r': pOut->push_back('\r'); break;
                case 't': pOut->push_back('\t'); break;
                case 'u': {
                    unsigned cp = 0;   // 20261020 ZJH 码点
                    if (!hex4(&cp)) return false;
                    // 20261020 ZJH 高代理：后面必须跟一个 \u 低代理，合成一个码点
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (m_nPos + 1 >= m_sv.size() || m_sv[m_nPos] != '\\' || m_sv[m_nPos + 1] != 'u') return err("lone high surrogate");
                        m_nPos += 2;
                        unsigned lo = 0;
                        if (!hex4(&lo)) return false;
                        if (lo < 0xDC00 || lo > 0xDFFF) return err("bad low surrogate");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return err("lone low surrogate");
                    }
                    putUtf8(pOut, cp);
                    break;
                }
                default: return err("bad escape");
            }
        }
        return err("unterminated string");
    }
    bool number(JsonValue* pOut) {
        const size_t nStart = m_nPos;   // 20261020 ZJH 原文开头
        if (m_sv[m_nPos] == '-') ++m_nPos;
        // 20261020 ZJH 整数部分：0 或 1-9 开头的一串
        if (m_nPos >= m_sv.size()) return err("bad number");
        if (m_sv[m_nPos] == '0') ++m_nPos;
        else if (m_sv[m_nPos] >= '1' && m_sv[m_nPos] <= '9') { while (m_nPos < m_sv.size() && m_sv[m_nPos] >= '0' && m_sv[m_nPos] <= '9') ++m_nPos; }
        else return err("bad number");
        // 20261020 ZJH 小数部分
        if (m_nPos < m_sv.size() && m_sv[m_nPos] == '.') {
            ++m_nPos;
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] < '0' || m_sv[m_nPos] > '9') return err("bad number");
            while (m_nPos < m_sv.size() && m_sv[m_nPos] >= '0' && m_sv[m_nPos] <= '9') ++m_nPos;
        }
        // 20261020 ZJH 指数部分
        if (m_nPos < m_sv.size() && (m_sv[m_nPos] == 'e' || m_sv[m_nPos] == 'E')) {
            ++m_nPos;
            if (m_nPos < m_sv.size() && (m_sv[m_nPos] == '+' || m_sv[m_nPos] == '-')) ++m_nPos;
            if (m_nPos >= m_sv.size() || m_sv[m_nPos] < '0' || m_sv[m_nPos] > '9') return err("bad number");
            while (m_nPos < m_sv.size() && m_sv[m_nPos] >= '0' && m_sv[m_nPos] <= '9') ++m_nPos;
        }
        pOut->m_eType = JsonValue::Type::Number;
        pOut->m_strText.assign(m_sv.substr(nStart, m_nPos - nStart));
        // 20261020 ZJH from_chars 不看区域设置（strtod 会：宿主进程哪天设了逗号小数点的区域就读错）；语法已核过
        const char* pBegin = pOut->m_strText.data();
        const auto res = std::from_chars(pBegin, pBegin + pOut->m_strText.size(), pOut->m_dValue);
        // 20261020 ZJH 超范围（1e999 / 1e-999）：from_chars 不写结果，交给 strtod 给 ±HUGE_VAL 或 0
        if (res.ec == std::errc::result_out_of_range) pOut->m_dValue = std::strtod(pOut->m_strText.c_str(), nullptr);
        return true;
    }

    std::string_view m_sv;          // 20261020 ZJH 整段文字
    size_t           m_nPos = 0;    // 20261020 ZJH 读到哪
    int              m_nMaxDepth;   // 20261020 ZJH 嵌套上限
    std::string      m_strWhy;      // 20261020 ZJH 坏的原因
};

// 20261020 ZJH 简写：解析整段
inline bool parseJson(std::string_view sv, JsonValue* pOut, std::string* pErr = nullptr) {
    return JsonParser::parse(sv, pOut, pErr);
}

// ===========================================================================
// JSON 写
// ===========================================================================
// 20261020 ZJH 字符串加引号并转义（" \ 与控制字符；非 ASCII 的 UTF-8 原样）
inline std::string jsonQuote(std::string_view s) {
    std::string out;   // 20261020 ZJH 结果
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (const char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {   // 20261020 ZJH 别的控制字符写 \u00XX
                    char sz[8];
                    std::snprintf(sz, sizeof(sz), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
                    out += sz;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
    return out;
}

// 20261020 ZJH 拼一个 JSON 对象（按调用次序写成员）：JsonObjectWriter w; w.str("a", "x").num("b", 3); w.text()
class JsonObjectWriter {
public:
    JsonObjectWriter& str(std::string_view key, std::string_view val) { return raw(key, jsonQuote(val)); }
    JsonObjectWriter& num(std::string_view key, long long n) { return raw(key, std::to_string(n)); }
    JsonObjectWriter& real(std::string_view key, double d) {
        if (!std::isfinite(d)) return raw(key, "null");   // 20261020 ZJH JSON 没有 inf / nan
        char sz[32];   // 20261020 ZJH to_chars 给最短的往返写法、不看区域设置
        const auto res = std::to_chars(sz, sz + sizeof(sz), d);
        return raw(key, std::string_view(sz, static_cast<size_t>(res.ptr - sz)));
    }
    JsonObjectWriter& boolean(std::string_view key, bool b) { return raw(key, b ? "true" : "false"); }
    // 20261020 ZJH 原样放一段已经是 JSON 的文字（数组、嵌套对象）
    JsonObjectWriter& raw(std::string_view key, std::string_view json) {
        if (!m_str.empty()) m_str.push_back(',');
        m_str += jsonQuote(key);
        m_str.push_back(':');
        m_str.append(json.data(), json.size());
        return *this;
    }
    std::string text() const { return "{" + m_str + "}"; }

private:
    std::string m_str;   // 20261020 ZJH 已写的成员（不含花括号）
};

// 20261020 ZJH Q15d：把一个 JSON 值写回文字（成员按次序、数照原文、字符串转义）；nIndent 0 = 紧凑，> 0 = 每层缩进 nIndent 个空格（MERLIC 的 JSON indentation level）
inline void jsonDumpTo(const JsonValue& v, int nIndent, int nLevel, std::string* pOut) {
    switch (v.type()) {
        case JsonValue::Type::Null: *pOut += "null"; return;
        case JsonValue::Type::Bool: *pOut += v.toBool() ? "true" : "false"; return;
        case JsonValue::Type::Number: *pOut += v.numberText(); return;
        case JsonValue::Type::String: *pOut += jsonQuote(v.toStr()); return;
        case JsonValue::Type::Array:
        case JsonValue::Type::Object: break;
    }
    const bool bObject = v.isObject();   // 20261020 ZJH 对象还是数组
    if (v.size() == 0) {                 // 20261020 ZJH 空的写在一行
        *pOut += bObject ? "{}" : "[]";
        return;
    }
    pOut->push_back(bObject ? '{' : '[');
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) pOut->push_back(',');
        if (nIndent > 0) {   // 20261020 ZJH 换行 + 下一层的缩进
            pOut->push_back('\n');
            pOut->append(static_cast<size_t>((nLevel + 1) * nIndent), ' ');
        }
        if (bObject) {
            *pOut += jsonQuote(v.keyAt(i));
            *pOut += nIndent > 0 ? ": " : ":";
        }
        jsonDumpTo(v.at(i), nIndent, nLevel + 1, pOut);
    }
    if (nIndent > 0) {   // 20261020 ZJH 收尾：换行 + 本层的缩进
        pOut->push_back('\n');
        pOut->append(static_cast<size_t>(nLevel * nIndent), ' ');
    }
    pOut->push_back(bObject ? '}' : ']');
}
inline std::string jsonDump(const JsonValue& v, int nIndent = 0) {
    std::string strOut;   // 20261020 ZJH 结果
    jsonDumpTo(v, nIndent < 0 ? 0 : nIndent, 0, &strOut);   // 20261020 ZJH 负的缩进当紧凑
    return strOut;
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
        const int nNeed = fn(buf.data(), static_cast<int>(buf.size()));
        if (nNeed <= 0) return std::string();                                       // 20261020 ZJH 查不到
        if (nNeed <= static_cast<int>(buf.size())) return std::string(buf.c_str());   // 20261020 ZJH 放下了
        buf.assign(static_cast<size_t>(nNeed) + 256, '\0');                          // 20261020 ZJH 开够（多给一点余量）
    }
    return std::string();
}
inline std::string hostStatus(const QuartzCommHostApi* p) {
    return hostQuery([p](char* pOut, int n) { return p->getStatus(p->pCtx, pOut, n); });
}
inline std::string hostRecipes(const QuartzCommHostApi* p) {
    return hostQuery([p](char* pOut, int n) { return p->getRecipes(p->pCtx, pOut, n); });
}
// 20261020 ZJH Q15g（ABI 1.2）：结果区清单 [{name, type, slot}]（只有按 1.2 编的插件能用：宿主表才有 getLayout）
inline std::string hostLayout(const QuartzCommHostApi* p) {
    return hostQuery([p](char* pOut, int n) { return p->getLayout(p->pCtx, pOut, n); });
}
inline std::string hostResult(const QuartzCommHostApi* p, unsigned nResultId) {
    return hostQuery([p, nResultId](char* pOut, int n) { return p->getResult(p->pCtx, nResultId, pOut, n); });
}
inline std::string hostResults(const QuartzCommHostApi* p, int nMax) {
    return hostQuery([p, nMax](char* pOut, int n) { return p->getResults(p->pCtx, nMax, pOut, n); });
}
// 20261020 ZJH 写实例日志（级别 QUARTZ_COMM_LOG_*）
inline void hostLog(const QuartzCommHostApi* p, int nLevel, const std::string& strText) {
    if (p && p->log) p->log(p->pCtx, nLevel, strText.c_str());
}

// 20261020 ZJH Q15d 评审 A-M7：是不是合法 UTF-8（宿主的 JSON 只收 UTF-8；对端发来的原文拼进 JSON 之前先核，GBK 现场常见）。
// 不许孤立续字节、截断、过长编码、代理区、超出 U+10FFFF
inline bool isValidUtf8(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        int nMore = 0;          // 20261020 ZJH 后续字节数
        unsigned cpMin = 0;     // 20261020 ZJH 这个长度最小的码点（防过长编码）
        if (c < 0x80) { ++i; continue; }
        if ((c & 0xE0) == 0xC0) { nMore = 1; cpMin = 0x80; }
        else if ((c & 0xF0) == 0xE0) { nMore = 2; cpMin = 0x800; }
        else if ((c & 0xF8) == 0xF0) { nMore = 3; cpMin = 0x10000; }
        else return false;
        if (i + static_cast<size_t>(nMore) >= s.size()) return false;   // 20261020 ZJH 截断（后续字节不够）
        unsigned cp = c & (0x3F >> nMore);
        for (int k = 1; k <= nMore; ++k) {
            const unsigned char cc = static_cast<unsigned char>(s[i + static_cast<size_t>(k)]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (cp < cpMin || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;   // 20261020 ZJH 过长编码 / 超范围 / 代理区
        i += static_cast<size_t>(nMore) + 1;
    }
    return true;
}

// 20261020 ZJH 事件类型 → 名字（日志、示例用；认不出 = "Unknown"）
inline const char* eventName(int nType) {
    switch (nType) {
        case QUARTZ_COMM_EVENT_STATE_CHANGED: return "StateChanged";
        case QUARTZ_COMM_EVENT_READY: return "Ready";
        case QUARTZ_COMM_EVENT_RECIPE_PREPARED: return "RecipePrepared";
        case QUARTZ_COMM_EVENT_RECIPE_UNPREPARED: return "RecipeUnprepared";
        case QUARTZ_COMM_EVENT_JOB_STARTED: return "JobStarted";
        case QUARTZ_COMM_EVENT_RESULT_READY: return "ResultReady";
        case QUARTZ_COMM_EVENT_ERROR: return "Error";
        case QUARTZ_COMM_EVENT_ACTION_DONE: return "ActionDone";
        case QUARTZ_COMM_EVENT_SHUTDOWN: return "Shutdown";
        case QUARTZ_COMM_EVENT_RECIPES_CHANGED: return "RecipesChanged";   // 20261020 ZJH Q15d
        case QUARTZ_COMM_EVENT_LAYOUT_CHANGED: return "LayoutChanged";     // 20261020 ZJH Q15g（ABI 1.2；评审 B-I6）
        default: return "Unknown";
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
        const JsonValue& v = objParams[key];
        return v.isString() ? v.toStr() : strDef;
    }
    long long paramInt(std::string_view key, long long nDef = 0) const { return objParams[key].toInt(nDef); }
    double paramReal(std::string_view key, double dDef = 0.0) const { return objParams[key].toDouble(dDef); }
    bool paramBool(std::string_view key, bool bDef = false) const { return objParams[key].toBool(bDef); }
};

// 20261020 ZJH 读实例配置；坏了返回假 + 原因
inline bool parseInstanceConfig(const char* szConfig, InstanceConfig* pOut, std::string* pErr = nullptr) {
    JsonValue root;   // 20261020 ZJH 整份
    if (!parseJson(szConfig ? std::string_view(szConfig) : std::string_view(), &root, pErr)) return false;
    if (!root.isObject()) {
        if (pErr) *pErr = "config is not an object";
        return false;
    }
    pOut->nId = root["id"].toInt(0);
    pOut->strName = root["name"].toStr();
    pOut->strAccess = root["access"].toStr();
    pOut->strLogLevel = root["logLevel"].toStr();
    pOut->objParams = root["params"];
    return true;   // 20261020 ZJH 读成了
}

}   // namespace quartz::commkit
