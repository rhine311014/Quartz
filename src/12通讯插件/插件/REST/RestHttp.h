#pragma once
// 20261020 ZJH Q15e-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R2，取舍 E-a）：REST 插件的 HTTP/1.1 编解码（header-only 纯逻辑）。
// 不碰套接字：从收到的字节里取一个完整的请求（请求行、头、按 Content-Length 取体；半包等、管线化按序取）、百分号解码、查询参数、拼应答。
// 只做服务端要的那一小块（RFC 9112）：GET / POST / HEAD，Content-Length，keep-alive；分块传输编码回 501。插件（Rest.cpp）与用例共用
#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace quartz::resthttp {

constexpr std::size_t kMaxHeaderBytes = 16 * 1024;   // 20261020 ZJH 请求行 + 头最多多少字节（超了 431）
constexpr std::size_t kMaxBodyBytes = 64 * 1024;     // 20261020 ZJH 请求体最多多少字节（超了 413：动作的 JSON 很小）
constexpr std::size_t kMaxHeaders = 100;             // 20261020 ZJH 最多多少个头（超了 431）

// 20261020 ZJH 取请求的结论
enum class Parse { Ok, NeedMore, Error };

// 20261020 ZJH 一个请求
struct Request {
    std::string strMethod;                                   // 20261020 ZJH 方法（大写，原样）
    std::string strTarget;                                   // 20261020 ZJH 请求目标原文（含查询串）
    std::string strPath;                                     // 20261020 ZJH 解码后的路径（不含查询串）
    std::vector<std::pair<std::string, std::string>> vecQuery;   // 20261020 ZJH 解码后的查询参数（按出现次序）
    int         nMinor = 1;                                  // 20261020 ZJH HTTP/1.x 的 x
    std::vector<std::pair<std::string, std::string>> vecHeaders;  // 20261020 ZJH 头（名字转小写、值去掉两头空白）
    std::string strBody;                                     // 20261020 ZJH 体
    bool        bKeepAlive = true;                           // 20261020 ZJH 应答后连接留着

    // 20261020 ZJH 取一个头（名字小写；没有返回空）
    std::string header(std::string_view name) const {
        for (const auto& pr : vecHeaders) {           // 20261031 ZJH 逐个头比对名字
            if (pr.first == name) return pr.second;   // 20261020 ZJH 第一个同名的
        }
        return std::string();  // 20261031 ZJH 没有这个头：返回空串
    }
    // 20261020 ZJH 取一个查询参数；*pFound = 有没有这个键
    std::string query(std::string_view key, bool* pFound = nullptr) const {
        for (const auto& pr : vecQuery) {  // 20261031 ZJH 逐个查询参数比对键
            if (pr.first != key) continue;  // 20261031 ZJH 键不同就看下一个
            if (pFound) *pFound = true;     // 20261031 ZJH 告诉调用方找到了
            return pr.second;   // 20261020 ZJH 第一个同名的
        }
        if (pFound) *pFound = false;        // 20261031 ZJH 告诉调用方没找到
        return std::string();               // 20261031 ZJH 没有这个键：返回空串
    }
};

// 20261020 ZJH 状态码的说法（应答状态行用）
inline const char* reasonPhrase(int nStatus) {
    switch (nStatus) {  // 20261031 ZJH 按状态码挑说法
        case 200: return "OK";  // 20261031 ZJH 成功
        case 400: return "Bad Request";  // 20261031 ZJH 请求格式错
        case 403: return "Forbidden";    // 20261031 ZJH 禁止访问
        case 404: return "Not Found";    // 20261031 ZJH 路径不存在
        case 405: return "Method Not Allowed";  // 20261031 ZJH 方法不允许
        case 408: return "Request Timeout";     // 20261031 ZJH 请求超时
        case 411: return "Length Required";     // 20261031 ZJH 缺 Content-Length
        case 413: return "Content Too Large";   // 20261031 ZJH 请求体太大
        case 414: return "URI Too Long";        // 20261031 ZJH 请求目标太长
        case 415: return "Unsupported Media Type";  // 20261031 ZJH 媒体类型不支持
        case 421: return "Misdirected Request";     // 20261031 ZJH 请求发错了服务器
        case 431: return "Request Header Fields Too Large";  // 20261031 ZJH 请求头太大
        case 500: return "Internal Server Error";            // 20261031 ZJH 服务端内部错误
        case 501: return "Not Implemented";                  // 20261031 ZJH 功能没实现
        case 503: return "Service Unavailable";              // 20261031 ZJH 服务暂不可用
        case 505: return "HTTP Version Not Supported";       // 20261031 ZJH HTTP 版本不支持
        default: return "Unknown";  // 20261031 ZJH 未列出的状态码
    }
}

// 20261020 ZJH 一个十六进制数字的值（不是返回 -1）
inline int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';  // 20261031 ZJH 0–9
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;  // 20261031 ZJH 小写 a–f
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;  // 20261031 ZJH 大写 A–F
    return -1;  // 20261031 ZJH 不是十六进制数字
}

// 20261020 ZJH 百分号解码；bPlusIsSpace = 查询串里 + 当空格（表单编码）。%XX 不完整 / 不是十六进制 / 解出 NUL → 假
inline bool percentDecode(std::string_view s, bool bPlusIsSpace, std::string* pOut) {
    std::string strOut;   // 20261020 ZJH 结果
    strOut.reserve(s.size());  // 20261031 ZJH 解码后不会比原文长，按原长预留
    for (std::size_t i = 0; i < s.size(); ++i) {   // 20261031 ZJH 逐个字符扫原文
        const char c = s[i];   // 20261020 ZJH 当前字符
        if (c == '%') {        // 20261031 ZJH 百分号转义：后面跟两个十六进制位
            if (i + 2 >= s.size()) return false;   // 20261020 ZJH 后面不够两个字符
            const int nHi = hexValue(s[i + 1]);   // 20261020 ZJH 高四位
            const int nLo = hexValue(s[i + 2]);   // 20261020 ZJH 低四位
            if (nHi < 0 || nLo < 0) return false;                        // 20261031 ZJH 有一位不是十六进制就拒
            const char cDecoded = static_cast<char>((nHi << 4) | nLo);   // 20261020 ZJH 解出来的字节
            if (cDecoded == '\0') return false;   // 20261020 ZJH 不收 NUL（路径与参数里都没有正当用途）
            strOut.push_back(cDecoded);           // 20261031 ZJH 收下解出的字节
            i += 2;   // 20261020 ZJH 跳过两个十六进制字符
        } else if (c == '+' && bPlusIsSpace) {    // 20261031 ZJH 查询串里的加号当空格
            strOut.push_back(' ');                // 20261031 ZJH 加号换成空格
        } else {      // 20261031 ZJH 其它字符照抄
            strOut.push_back(c);                  // 20261031 ZJH 原样收下
        }
    }
    *pOut = std::move(strOut);                    // 20261031 ZJH 全部解码成功才写回调用方
    return true;  // 20261031 ZJH 解码成功
}

// 20261020 ZJH 查询串（? 后面那段，不含 ?）拆成键值；空段跳过、没有 = 的值为空；解码失败 → 假
inline bool parseQuery(std::string_view q, std::vector<std::pair<std::string, std::string>>* pOut) {
    pOut->clear();          // 20261031 ZJH 先清空输出
    std::size_t nPos = 0;   // 20261020 ZJH 这一段的开头
    while (nPos <= q.size()) {                  // 20261031 ZJH 逐段拆，等号成立是为了处理末尾的空段
        std::size_t nAmp = q.find('&', nPos);   // 20261020 ZJH 这一段的结尾
        if (nAmp == std::string_view::npos) nAmp = q.size();        // 20261031 ZJH 最后一段没有 & 结尾，到串尾为止
        const std::string_view seg = q.substr(nPos, nAmp - nPos);   // 20261020 ZJH 一段 key=value
        if (!seg.empty()) {                     // 20261031 ZJH 空段（如连续两个 &）跳过
            const std::size_t nEq = seg.find('=');   // 20261020 ZJH 等号位置
            std::string strKey, strValue;            // 20261020 ZJH 解码后的键与值
            if (!percentDecode(seg.substr(0, nEq), true, &strKey)) return false;  // 20261031 ZJH 解码键，失败就整体失败
            if (nEq != std::string_view::npos && !percentDecode(seg.substr(nEq + 1), true, &strValue)) return false;  // 20261031 ZJH 有等号才解码值，没有等号值为空
            pOut->emplace_back(std::move(strKey), std::move(strValue));           // 20261031 ZJH 收下这一对键值
        }
        nPos = nAmp + 1;   // 20261020 ZJH 下一段
    }
    return true;           // 20261031 ZJH 全部拆完且解码成功
}

// 20261020 ZJH 字符串转小写（ASCII）
inline std::string lowerAscii(std::string_view s) {
    std::string strOut(s);   // 20261020 ZJH 结果
    for (char& c : strOut) {  // 20261031 ZJH 逐个字符看
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');  // 20261031 ZJH 大写字母转小写，其它不动
    }
    return strOut;            // 20261031 ZJH 返回小写后的串
}

// 20261020 ZJH 去掉两头的空格与制表符（RFC 的 OWS）
inline std::string_view trimOws(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);  // 20261031 ZJH 去掉开头的空白
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);    // 20261031 ZJH 去掉结尾的空白
    return s;  // 20261031 ZJH 返回去掉空白后的视图（不拷贝）
}

// 20261020 ZJH 头名字里能出现的字符（RFC 9110 的 token）
inline bool isTokenChar(char c) {
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return true;  // 20261031 ZJH 字母与数字都算
    switch (c) {  // 20261031 ZJH 其余按 RFC 列的符号表判
        case '!': case '#': case '$': case '%': case '&': case '\'': case '*': case '+': case '-': case '.': case '^': case '_': case '`': case '|': case '~': return true;  // 20261031 ZJH 这些符号也算
        default: return false;  // 20261031 ZJH 其它字符都不算
    }
}

// 20261020 ZJH 一个逗号分隔的头值里有没有某个词（不分大小写；Connection: keep-alive, Upgrade 这种）
inline bool hasToken(std::string_view value, std::string_view token) {
    std::size_t nPos = 0;   // 20261020 ZJH 这一项的开头
    while (nPos <= value.size()) {                    // 20261031 ZJH 逐项拆，等号成立是为了处理末尾的空项
        std::size_t nComma = value.find(',', nPos);   // 20261020 ZJH 这一项的结尾
        if (nComma == std::string_view::npos) nComma = value.size();  // 20261031 ZJH 最后一项到串尾为止
        if (lowerAscii(trimOws(value.substr(nPos, nComma - nPos))) == token) return true;  // 20261031 ZJH 去空白、转小写后与目标词相等就算有
        nPos = nComma + 1;  // 20261031 ZJH 跳过逗号看下一项
    }
    return false;           // 20261031 ZJH 所有项都不是这个词
}

// 20261020 ZJH 是不是合法 UTF-8（与工具头 kit::isValidUtf8 同一规则；这个头不依赖工具头，自带一份）
inline bool isUtf8(std::string_view s) {
    std::size_t i = 0;   // 20261020 ZJH 读到哪
    while (i < s.size()) {      // 20261031 ZJH 逐个码点检查
        const unsigned char c = static_cast<unsigned char>(s[i]);  // 20261031 ZJH 当前首字节
        int nMore = 0;          // 20261020 ZJH 后续字节数
        unsigned cpMin = 0;     // 20261020 ZJH 这个长度最小的码点（防过长编码）
        if (c < 0x80) { ++i; continue; }  // 20261031 ZJH ASCII 单字节，直接通过
        if ((c & 0xE0) == 0xC0) { nMore = 1; cpMin = 0x80; }  // 20261031 ZJH 两字节序列
        else if ((c & 0xF0) == 0xE0) { nMore = 2; cpMin = 0x800; }           // 20261031 ZJH 三字节序列
        else if ((c & 0xF8) == 0xF0) { nMore = 3; cpMin = 0x10000; }         // 20261031 ZJH 四字节序列
        else return false;  // 20261031 ZJH 其它首字节都非法
        if (i + static_cast<std::size_t>(nMore) >= s.size()) return false;   // 20261020 ZJH 截断
        unsigned cp = c & (0x3F >> nMore);  // 20261031 ZJH 首字节里属于码点的那几位
        for (int k = 1; k <= nMore; ++k) {  // 20261031 ZJH 逐个读后续字节
            const unsigned char cc = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);  // 20261031 ZJH 第 k 个后续字节
            if ((cc & 0xC0) != 0x80) return false;  // 20261031 ZJH 后续字节必须是 10xxxxxx
            cp = (cp << 6) | (cc & 0x3F);           // 20261031 ZJH 拼进码点
        }
        if (cp < cpMin || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;   // 20261020 ZJH 过长编码 / 超范围 / 代理区
        i += static_cast<std::size_t>(nMore) + 1;   // 20261031 ZJH 跳过这个完整的字符
    }
    return true;  // 20261031 ZJH 全部字节都合法
}

// 20261020 ZJH Q15e 评审 A-M4：原始目标写进日志前，可见 ASCII 以外的字节（控制字符、ESC、非 ASCII）一律换成 ?
inline std::string printableTarget(std::string_view s) {
    std::string strOut(s);   // 20261020 ZJH 结果
    for (char& c : strOut) {  // 20261031 ZJH 逐个字节看
        if (c < 0x21 || c > 0x7E) c = '?';  // 20261031 ZJH 可见 ASCII 以外的换成问号
    }
    return strOut;            // 20261031 ZJH 返回可安全写进日志的目标
}

// 20261020 ZJH 从 buf 开头取一个完整的请求。Ok：*pUsed = 这个请求占的字节；NeedMore：还没收全；
// Error：*pStatus = 该回的状态码（400 / 411 / 413 / 414 / 431 / 501 / 505）、*pWhy = 原因（英文，进 ApiError 的 message）——之后这个连接要关（字节流已经对不上）。
// pWantsContinue（可空）：NeedMore 时置真 = 头已收全、带 Expect: 100-continue、体还没到——调用方该先回一行 100 Continue
// （Q15e 评审 A-M5 / B-M11：.NET Framework 客户端否则每个 POST 白等约 350 ms）
inline Parse takeRequest(std::string_view buf, Request* pOut, std::size_t* pUsed, int* pStatus, std::string* pWhy, bool* pWantsContinue = nullptr) {
    if (pWantsContinue) *pWantsContinue = false;  // 20261031 ZJH 缺省不需要先回 100 Continue
    // 20261020 ZJH 请求行之前的空行忽略（RFC 9112 2.2：至少忽略一个）
    std::size_t nStart = 0;   // 20261020 ZJH 请求行的开头
    while (nStart < buf.size() && (buf[nStart] == '\r' || buf[nStart] == '\n')) ++nStart;  // 20261031 ZJH 跳过请求行之前的空行
    if (nStart > kMaxHeaderBytes) {   // 20261020 ZJH 灌一堆空行：不再等
        *pStatus = 400;               // 20261031 ZJH 回 400
        *pWhy = "too many empty lines before request line";  // 20261031 ZJH 原因
        return Parse::Error;          // 20261031 ZJH 报错，连接要关
    }
    // 20261020 ZJH 找头的结尾：第一个空行（CRLF CRLF；只有 LF 的也认，RFC 9112 2.2 允许；空行里只有一个 CR 也算空）
    std::size_t nHeadEnd = std::string_view::npos;   // 20261020 ZJH 空行之后的第一个字节
    std::size_t nScan = nStart;                      // 20261020 ZJH 正在看的这一行的开头
    // 20261031 ZJH 一行一行往后找，直到遇到空行或数据不够
    for (;;) {
        const std::size_t nLf = buf.find('\n', nScan);   // 20261020 ZJH 这一行的结尾
        if (nLf == std::string_view::npos) break;        // 20261020 ZJH 这一行还没收全
        std::size_t nLen = nLf - nScan;                  // 20261020 ZJH 这一行的长度（去掉行尾 CR）
        if (nLen > 0 && buf[nLf - 1] == '\r') --nLen;    // 20261031 ZJH 行尾有 CR 就不算进长度
        if (nLen == 0) {   // 20261020 ZJH 空行（第一行不会是空的：前面跳过了空行）
            nHeadEnd = nLf + 1;  // 20261031 ZJH 头的结尾在空行之后
            break;
        }
        nScan = nLf + 1;         // 20261031 ZJH 下一行
    }
    if (nHeadEnd == std::string_view::npos) {          // 20261031 ZJH 没找到空行：头还没收全
        if (buf.size() - nStart > kMaxHeaderBytes) {   // 20261020 ZJH 头还没完就超了
            *pStatus = 431;  // 20261031 ZJH 回 431
            *pWhy = "request header too large";        // 20261031 ZJH 原因
            return Parse::Error;                       // 20261031 ZJH 报错，连接要关
        }
        return Parse::NeedMore;                        // 20261031 ZJH 还没超限，等更多字节
    }
    if (nHeadEnd - nStart > kMaxHeaderBytes) {         // 20261031 ZJH 收全了但超了上限
        *pStatus = 431;  // 20261031 ZJH 回 431
        *pWhy = "request header too large";            // 20261031 ZJH 原因
        return Parse::Error;                  // 20261031 ZJH 报错，连接要关
    }
    // 20261020 ZJH 按行切（去掉行尾的 CR）
    std::vector<std::string_view> vecLines;   // 20261020 ZJH 请求行 + 头行（不含最后的空行）
    std::size_t nLine = nStart;               // 20261020 ZJH 这一行的开头
    while (nLine < nHeadEnd) {                // 20261031 ZJH 逐行切到头的结尾为止
        const std::size_t nLf = buf.find('\n', nLine);   // 20261020 ZJH 这一行的结尾
        std::string_view line = buf.substr(nLine, nLf - nLine);  // 20261031 ZJH 这一行（可能带行尾 CR）
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);  // 20261031 ZJH 去掉行尾的 CR
        if (line.empty()) break;   // 20261020 ZJH 空行：头结束
        vecLines.push_back(line);  // 20261031 ZJH 收下这一行
        nLine = nLf + 1;           // 20261031 ZJH 下一行
    }
    Request req;   // 20261020 ZJH 结果
    // 20261020 ZJH 请求行：方法 SP 目标 SP HTTP/1.x（单个空格分开）
    const std::string_view reqLine = vecLines.empty() ? std::string_view() : vecLines[0];
    const std::size_t nSp1 = reqLine.find(' ');                                                       // 20261020 ZJH 第一个空格
    const std::size_t nSp2 = nSp1 == std::string_view::npos ? nSp1 : reqLine.find(' ', nSp1 + 1);     // 20261020 ZJH 第二个空格
    // 20261020 ZJH 两个连着的空格不用单判：目标为空、或第三个空格的检查都会拒（Q15e 变异 H07：原来的那一条是重复的）
    if (nSp1 == std::string_view::npos || nSp2 == std::string_view::npos || nSp1 == 0 || reqLine.find(' ', nSp2 + 1) != std::string_view::npos) {
        *pStatus = 400;  // 20261031 ZJH 回 400
        *pWhy = "malformed request line";  // 20261031 ZJH 原因
        return Parse::Error;               // 20261031 ZJH 报错，连接要关
    }
    req.strMethod = std::string(reqLine.substr(0, nSp1));  // 20261031 ZJH 方法是第一个空格之前的部分
    for (const char c : req.strMethod) {                   // 20261031 ZJH 方法的每个字符都要是 token 字符
        if (!isTokenChar(c)) {  // 20261031 ZJH 有非法字符就拒
            *pStatus = 400;     // 20261031 ZJH 回 400
            *pWhy = "malformed method";                    // 20261031 ZJH 原因
            return Parse::Error;  // 20261031 ZJH 报错，连接要关
        }
    }
    req.strTarget = std::string(reqLine.substr(nSp1 + 1, nSp2 - nSp1 - 1));  // 20261031 ZJH 目标是两个空格之间的部分
    const std::string_view version = reqLine.substr(nSp2 + 1);   // 20261020 ZJH 版本
    // 20261031 ZJH 版本必须正好是 HTTP/1.0 或 HTTP/1.1
    if (version.size() != 8 || version.substr(0, 7) != "HTTP/1." || (version[7] != '0' && version[7] != '1')) {
        *pStatus = version.substr(0, 5) == "HTTP/" ? 505 : 400;   // 20261020 ZJH HTTP/2.0 之类：版本不支持；别的：格式错
        *pWhy = "unsupported HTTP version";                       // 20261031 ZJH 原因
        return Parse::Error;  // 20261031 ZJH 报错，连接要关
    }
    req.nMinor = version[7] - '0';               // 20261031 ZJH 记下次版本号 0 或 1
    // 20261020 ZJH Q15e 评审 B-M11：absolute-form（http://主机[:端口]/路径，RFC 9112 3.2.2 要求服务端接受）去掉方案与主机，按 origin-form 处理
    for (const char* szScheme : {"http://", "https://"}) {
        const std::string strScheme(szScheme);   // 20261020 ZJH 方案前缀
        // 20261031 ZJH 前缀不是这个方案就试下一个（不分大小写）
        if (lowerAscii(std::string_view(req.strTarget).substr(0, strScheme.size())) != strScheme) continue;
        const std::size_t nSlash = req.strTarget.find('/', strScheme.size());   // 20261020 ZJH 主机之后的第一个 /
        // 20261031 ZJH 没有路径就当根路径，否则从主机后的斜杠起取
        req.strTarget = nSlash == std::string::npos ? std::string("/") : req.strTarget.substr(nSlash);
        break;
    }
    // 20261020 ZJH 目标：只收 origin-form（/ 开头）；路径与查询串分开解码
    if (req.strTarget.empty() || req.strTarget[0] != '/') {
        *pStatus = 400;  // 20261031 ZJH 回 400
        *pWhy = "request target must start with /";  // 20261031 ZJH 原因
        return Parse::Error;  // 20261031 ZJH 报错，连接要关
    }
    if (req.strTarget.size() > 4096) {               // 20261031 ZJH 目标超过 4096 字节就拒
        *pStatus = 414;       // 20261031 ZJH 回 414
        *pWhy = "request target too long";           // 20261031 ZJH 原因
        return Parse::Error;  // 20261031 ZJH 报错，连接要关
    }
    const std::size_t nQ = req.strTarget.find('?');   // 20261020 ZJH 查询串开头
    const std::string_view rawPath = std::string_view(req.strTarget).substr(0, nQ);   // 20261020 ZJH 路径原文
    // 20261031 ZJH 路径按普通百分号解码，查询串另拆成键值，任一失败都拒
    if (!percentDecode(rawPath, false, &req.strPath) ||
        (nQ != std::string::npos && !parseQuery(std::string_view(req.strTarget).substr(nQ + 1), &req.vecQuery))) {
        *pStatus = 400;  // 20261031 ZJH 回 400
        *pWhy = "bad percent-encoding in request target";  // 20261031 ZJH 原因
        return Parse::Error;  // 20261031 ZJH 报错，连接要关
    }
    // 20261020 ZJH Q15e 评审 A-M4：解出来的路径要是 UTF-8（错误消息会回显路径，JSON 只收 UTF-8）
    if (!isUtf8(req.strPath)) {
        *pStatus = 400;  // 20261031 ZJH 回 400
        *pWhy = "request path is not UTF-8";  // 20261031 ZJH 原因
        return Parse::Error;                  // 20261031 ZJH 报错，连接要关
    }
    // 20261020 ZJH 头：名字: 值；不许折行（obs-fold）、名字后面不许空白
    if (vecLines.size() - 1 > kMaxHeaders) {  // 20261031 ZJH 头的行数超上限（第一行是请求行，不算）
        *pStatus = 431;                       // 20261031 ZJH 回 431
        *pWhy = "too many header fields";     // 20261031 ZJH 原因
        return Parse::Error;                  // 20261031 ZJH 报错，连接要关
    }
    long long nContentLength = -1;   // 20261020 ZJH Content-Length（-1 = 没有）
    for (std::size_t i = 1; i < vecLines.size(); ++i) {                  // 20261031 ZJH 逐行解析头，第 0 行是请求行跳过
        const std::string_view line = vecLines[i];   // 20261020 ZJH 一行头
        const std::size_t nColon = line.find(':');   // 20261020 ZJH 冒号位置
        bool bNameOk = nColon != std::string_view::npos && nColon > 0;   // 20261020 ZJH 名字合规
        for (std::size_t k = 0; bNameOk && k < nColon; ++k) bNameOk = isTokenChar(line[k]);  // 20261031 ZJH 名字里每个字符都要是 token 字符
        if (!bNameOk) {  // 20261031 ZJH 名字不合规就拒
            *pStatus = 400;  // 20261031 ZJH 回 400
            *pWhy = "malformed header field";  // 20261031 ZJH 原因
            return Parse::Error;               // 20261031 ZJH 报错，连接要关
        }
        std::string strName = lowerAscii(line.substr(0, nColon));                 // 20261020 ZJH 名字（小写）
        const std::string strValue(trimOws(line.substr(nColon + 1)));            // 20261020 ZJH 值
        if (strName == "content-length") {  // 20261031 ZJH Content-Length 头：解析并核对
            long long n = 0;   // 20261020 ZJH 这一个头的值
            bool bDigits = !strValue.empty() && strValue.size() <= 12;   // 20261020 ZJH 只许数字、最多 12 位（远超上限也不溢出）
            for (const char c : strValue) {  // 20261031 ZJH 逐个字符核对并累加
                bDigits = bDigits && c >= '0' && c <= '9';               // 20261031 ZJH 一旦遇到非数字就保持为假
                if (bDigits) n = n * 10 + (c - '0');                     // 20261031 ZJH 十进制累加
            }
            if (!bDigits || (nContentLength >= 0 && nContentLength != n)) {   // 20261020 ZJH 不是数 / 两个对不上（请求走私的典型样子）
                *pStatus = 400;  // 20261031 ZJH 回 400
                *pWhy = "invalid Content-Length";  // 20261031 ZJH 原因
                return Parse::Error;               // 20261031 ZJH 报错，连接要关
            }
            nContentLength = n;                 // 20261031 ZJH 记下体长
        }
        if (strName == "transfer-encoding") {   // 20261020 ZJH 分块传输不做（客户端发小 JSON 都带 Content-Length）
            *pStatus = 501;                     // 20261031 ZJH 回 501
            *pWhy = "Transfer-Encoding is not supported; send Content-Length";  // 20261031 ZJH 原因
            return Parse::Error;                // 20261031 ZJH 报错，连接要关
        }
        req.vecHeaders.emplace_back(std::move(strName), strValue);              // 20261031 ZJH 收下这个头
    }
    if (nContentLength > static_cast<long long>(kMaxBodyBytes)) {               // 20261031 ZJH 体长超上限就拒
        *pStatus = 413;  // 20261031 ZJH 回 413
        *pWhy = "request body too large";  // 20261031 ZJH 原因
        return Parse::Error;               // 20261031 ZJH 报错，连接要关
    }
    // 20261020 ZJH Q15e 评审 A-M6：POST 不带 Content-Length：回 411 并关——当空体处理的话，体字节会接到下一个请求前面、应答串位
    if (nContentLength < 0 && req.strMethod == "POST") {
        *pStatus = 411;  // 20261031 ZJH 回 411
        *pWhy = "POST needs a Content-Length";  // 20261031 ZJH 原因
        return Parse::Error;                    // 20261031 ZJH 报错，连接要关
    }
    // 20261020 ZJH 体：按 Content-Length 取，不够等
    const std::size_t nBody = nContentLength < 0 ? 0 : static_cast<std::size_t>(nContentLength);   // 20261020 ZJH 体长
    if (buf.size() - nHeadEnd < nBody) {  // 20261031 ZJH 体还没收全
        if (pWantsContinue) {   // 20261020 ZJH 头收全了、体还没到：要不要先回 100 Continue
            for (const auto& pr : req.vecHeaders) {  // 20261031 ZJH 找 Expect 头
                if (pr.first == "expect" && lowerAscii(pr.second) == "100-continue") *pWantsContinue = true;  // 20261031 ZJH 带了 Expect: 100-continue 就告诉调用方
            }
        }
        return Parse::NeedMore;  // 20261031 ZJH 等体收全
    }
    req.strBody = std::string(buf.substr(nHeadEnd, nBody));  // 20261031 ZJH 按体长取出请求体
    // 20261020 ZJH 连接留不留：1.1 缺省留（Connection: close 才关），1.0 缺省关（Connection: keep-alive 才留）
    const std::string strConn = req.header("connection");   // 20261020 ZJH Connection 头
    // 20261031 ZJH 1.1 看有没有 close，1.0 看有没有 keep-alive
    req.bKeepAlive = req.nMinor == 1 ? !hasToken(strConn, "close") : hasToken(strConn, "keep-alive");
    *pOut = std::move(req);  // 20261031 ZJH 交出整理好的请求
    *pUsed = nHeadEnd + nBody;  // 20261031 ZJH 这个请求占的字节：头加体
    return Parse::Ok;           // 20261031 ZJH 取到一个完整请求
}

// 20261020 ZJH 拼一个应答：状态行 + Content-Type / Content-Length / Cache-Control / x-event-session-id / Connection（+ 额外的头）+ 体；
// bHead = HEAD 请求：头照写（Content-Length 是 GET 时的体长），不写体
inline std::string response(int nStatus, std::string_view contentType, std::string_view body, std::string_view sessionId, bool bKeepAlive,
                            bool bHead = false, std::string_view extraHeaders = std::string_view()) {
    std::string strOut;   // 20261020 ZJH 结果
    strOut.reserve(body.size() + 256);  // 20261031 ZJH 预留体长加头的大小，少几次扩容
    char szLine[64];      // 20261020 ZJH 状态行与长度
    std::snprintf(szLine, sizeof(szLine), "HTTP/1.1 %d ", nStatus);  // 20261031 ZJH 状态行前半：版本与状态码
    strOut += szLine;     // 20261031 ZJH 接进结果
    strOut += reasonPhrase(nStatus);  // 20261031 ZJH 状态码的说法
    strOut += "\r\nContent-Type: ";   // 20261031 ZJH 内容类型头
    strOut += contentType;            // 20261031 ZJH 内容类型的值
    std::snprintf(szLine, sizeof(szLine), "\r\nContent-Length: %zu", body.size());  // 20261031 ZJH 内容长度头，HEAD 时也写 GET 的体长
    strOut += szLine;                 // 20261031 ZJH 接进结果
    strOut += "\r\nCache-Control: no-store";   // 20261020 ZJH 状态与结果都是活的，别让浏览器 / 代理缓存
    strOut += "\r\nX-Content-Type-Options: nosniff";   // 20261020 ZJH Q15e 评审 A-M7：浏览器别按内容猜类型
    if (!sessionId.empty()) {   // 20261020 ZJH 事件会话号（MERLIC 每个应答都带）
        strOut += "\r\nx-event-session-id: ";          // 20261031 ZJH 会话号头的名字
        strOut += sessionId;    // 20261031 ZJH 会话号的值
    }
    strOut += bKeepAlive ? "\r\nConnection: keep-alive" : "\r\nConnection: close";  // 20261031 ZJH 按调用方的意思声明留不留连接
    strOut += extraHeaders;   // 20261020 ZJH 调用方给的额外头（每个以 \r\n 开头，如 405 的 Allow）
    strOut += "\r\n\r\n";     // 20261031 ZJH 头结束的空行
    if (!bHead) strOut += body;  // 20261031 ZJH HEAD 请求不写体
    return strOut;               // 20261031 ZJH 返回整份应答字节
}

}   // namespace quartz::resthttp
