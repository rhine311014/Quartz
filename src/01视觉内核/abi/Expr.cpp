#include "Expr.h"
#include <QMetaType>
#include <QRegularExpression>
#include <algorithm>   // std::min / std::max
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::expr {

// ============================== 值 / 错误 ==============================
Value Value::number(double d) { Value v; v.kind = ValueKind::Number; v.dNum = d; return v; }
Value Value::boolean(bool b) { Value v; v.kind = ValueKind::Bool; v.bVal = b; return v; }  // 20261031 ZJH 造一个布尔值
Value Value::text(const QString& s) { Value v; v.kind = ValueKind::Text; v.strText = s; return v; }  // 20261031 ZJH 造一个文字值
Value Value::list(std::vector<Value> vec) { Value v; v.kind = ValueKind::List; v.vecList = std::move(vec); return v; }  // 20261031 ZJH 造一个列表值（元素整组移入）

// 20261031 ZJH 错误的人话写法：有位置带行列，没有只给原因
QString Error::toString() const {
    // 20260929 ZJH 有位置就带上「第 L 行第 C 列：」，给现场一眼对到表达式哪一处
    if (nLine <= 0) return strMessage;
    return QCoreApplication::translate("Expr", "第 %1 行第 %2 列：%3").arg(nLine).arg(nCol).arg(strMessage);  // 20261031 ZJH 「第 L 行第 C 列：原因」
}

// 20261031 ZJH 结果表里的一个 QVariant 转成表达式的值，类型不收时返回假并说明
bool valueFromVariant(const QVariant& v, Value* pOut, QString* pErr) {
    // 20260929 ZJH 结果表里各算子写的是 QVariant：数值型一律当数，bool 当真假，QString 当文字；别的（图、字典、嵌套列表……）不收
    switch (v.typeId()) {
        case QMetaType::Bool:  // 20261031 ZJH 布尔
            if (pOut) *pOut = Value::boolean(v.toBool());  // 20261031 ZJH 当真假
            return true;       // 20261031 ZJH 收下
        // 20261031 ZJH 各种整数与浮点类型一律当数
        case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
        case QMetaType::Double: case QMetaType::Float: case QMetaType::Short: case QMetaType::UShort:  // 20261031 ZJH 浮点与短整型
        case QMetaType::Long: case QMetaType::ULong: case QMetaType::Char: case QMetaType::SChar: case QMetaType::UChar:  // 20261031 ZJH 长整型与字符型也按数收
            if (pOut) *pOut = Value::number(v.toDouble());  // 20261031 ZJH 转成双精度数
            return true;  // 20261031 ZJH 收下
        case QMetaType::QString:  // 20261031 ZJH 字符串
            if (pOut) *pOut = Value::text(v.toString());    // 20261031 ZJH 当文字
            return true;          // 20261031 ZJH 收下
        default:                  // 20261031 ZJH 其余类型（图、字典、嵌套列表等）不收
            break;
    }
    // 20261031 ZJH 说明收不了的是什么类型，空值单独说
    if (pErr) *pErr = v.isValid() ? QCoreApplication::translate("Expr", "不是数、真假或文字（%1）").arg(QString::fromLatin1(v.typeName()))
                                  : QCoreApplication::translate("Expr", "不是数、真假或文字（空值）");
    return false;  // 20261031 ZJH 不收
}

// ============================== 节点 ==============================
// 20260929 ZJH 运算种类
enum class Op : unsigned char {
    Num, Bool, Text, Ref,          // 叶子：数 / 真假 / 文字字面量、引用
    Neg, Not,                      // 一元：负号、非
    Add, Sub, Mul, Div, Mod, Pow,  // 算术
    Lt, Le, Gt, Ge, Eq, Ne,        // 比较
    And, Or,                       // 逻辑（短路）
    Index,                         // 下标：a = 被取的，b = 下标
    Call                           // 函数：func + vecArgs
};
// 20260929 ZJH 内建函数
enum class Func : unsigned char { Abs, Sqrt, Round, Min, Max, Sum, Avg, Count, Contains, Regex };

// 20261031 ZJH 扁平节点表里的一个节点：运算种类、位置、字面量、子节点下标
struct Node {
    Op               op = Op::Num;    // 20261031 ZJH 运算种类
    int              nLine = 1;       // 位置：运算符 / 引用的左花括号 / 函数名 / 下标的左方括号 / 字面量起点
    int              nCol = 1;        // 20261031 ZJH 列
    double           dNum = 0.0;      // Num
    bool             bVal = false;    // Bool
    QString          strText;         // Text；Call 时是函数名（报错用）
    int              a = -1;          // 子节点下标：一元的操作数、二元的左边、下标的被取者
    int              b = -1;          // 二元的右边、下标的下标
    int              nRef = -1;       // Ref：引用表下标
    Func             func = Func::Abs;  // 20261031 ZJH Call：哪个内建函数
    std::vector<int> vecArgs;         // Call：参数节点下标
};

Program::Program() = default;         // 20261031 ZJH 构造空程序
Program::~Program() = default;        // 20261031 ZJH 析构（Node 在本文件里才完整）

// ============================== 词法 ==============================
namespace {
enum class Tok { End, Num, Str, Ref, Ident, LParen, RParen, LBracket, RBracket, Comma,  // 20261031 ZJH 词法单元种类：结束、数、文字、引用、名字、各种括号与运算符
                 Plus, Minus, Star, Slash, Percent, Caret, Bang, Lt, Le, Gt, Ge, EqEq, Ne, AndAnd, OrOr };

// 20261031 ZJH 一个词法单元：种类、位置、值
struct Token {
    Tok     tok = Tok::End;  // 20261031 ZJH 种类
    int     nPos = 0;       // 在原文里的下标
    int     nLen = 0;       // 长度
    int     nLine = 1;      // 行（1 起）
    int     nCol = 1;       // 列（1 起）
    double  dNum = 0.0;     // Num 的值
    QString strText;        // Str：转义后的值；Ident：名字
    QString strNode;        // Ref：节点名（已去首尾空白）
    QString strField;       // Ref：字段名
};

bool isAsciiLetter(QChar c) { return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z')); }  // 20261031 ZJH 只认 ASCII 字母（中文不算标识符）
bool isAsciiDigit(QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); }  // 20261031 ZJH 只认 ASCII 数字

// 20260929 ZJH 花括号里的原文 → 节点 / 字段（去首尾空白后切在最后一个点）；不合规返回假并说明
bool splitRef(const QString& strInner, QString* pNode, QString* pField, QString* pErr) {
    const QString s = strInner.trimmed();                     // 20261031 ZJH 去首尾空白
    if (s.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用是空的：要写成 {节点.字段}"); return false; }  // 20261031 ZJH 花括号里是空的：报错
    const qsizetype nDot = s.lastIndexOf(QLatin1Char('.'));   // 20260930 ZJH 合 main：与 QString 下标同型
    if (nDot < 0) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用要写成 {节点.字段}：「%1」里没有点").arg(s); return false; }  // 20261031 ZJH 没有点：报错
    const QString strNode = s.left(nDot).trimmed();           // 20261031 ZJH 最后一个点之前是节点名
    const QString strField = s.mid(nDot + 1).trimmed();       // 20261031 ZJH 最后一个点之后是字段名
    if (strNode.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用缺节点名：「%1」").arg(s); return false; }    // 20261031 ZJH 缺节点名：报错
    if (strField.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用缺字段名：「%1」").arg(s); return false; }   // 20261031 ZJH 缺字段名：报错
    *pNode = strNode;  // 20261031 ZJH 交回节点名
    *pField = strField;  // 20261031 ZJH 交回字段名
    return true;         // 20261031 ZJH 拆成功
}

// 20260929 ZJH 词法器：一次扫完，出错立刻停并给出位置
class Lexer {
public:
    explicit Lexer(const QString& s) : m_s(s) {}  // 20261031 ZJH 记下原文

    // 20261031 ZJH 扫完整段原文，逐个产出词法单元，最后补一个结束标记
    bool run(std::vector<Token>* pOut, Error* pErr) {
        while (true) {  // 20261031 ZJH 一直扫到结束或出错
            skipSpace();  // 20261031 ZJH 先跳过空白与换行
            Token t;      // 20261031 ZJH 本次的词法单元
            t.nPos = m_nPos;  // 20261031 ZJH 起点下标
            t.nLine = m_nLine;  // 20261031 ZJH 行
            t.nCol = m_nPos - m_nLineStart + 1;  // 20261031 ZJH 列 = 起点减去本行起点，从 1 起
            if (m_nPos >= m_s.size()) { t.tok = Tok::End; pOut->push_back(t); return true; }  // 20261031 ZJH 到头了：压一个结束标记收工
            const QChar c = m_s.at(m_nPos);      // 20261031 ZJH 当前字符
            if (isAsciiDigit(c) || (c == QLatin1Char('.') && isAsciiDigit(peek(1)))) {        // 20261031 ZJH 数字开头，或点后面跟数字：数
                if (!lexNumber(&t, pErr)) return false;  // 20261031 ZJH 按数解析，失败就停
            } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {                     // 20261031 ZJH 引号开头：文字
                if (!lexString(&t, pErr)) return false;  // 20261031 ZJH 按文字解析，失败就停
            } else if (c == QLatin1Char('{')) {          // 20261031 ZJH 左花括号开头：引用
                if (!lexRef(&t, pErr)) return false;     // 20261031 ZJH 按引用解析，失败就停
            } else if (isAsciiLetter(c) || c == QLatin1Char('_')) {  // 20261031 ZJH 字母或下划线开头：名字（函数名、true、false）
                int n = m_nPos;  // 20261031 ZJH 名字的结尾下标
                while (n < m_s.size() && (isAsciiLetter(m_s.at(n)) || isAsciiDigit(m_s.at(n)) || m_s.at(n) == QLatin1Char('_'))) ++n;  // 20261031 ZJH 字母、数字、下划线都算名字的一部分
                t.tok = Tok::Ident;  // 20261031 ZJH 名字
                t.strText = m_s.mid(m_nPos, n - m_nPos);  // 20261031 ZJH 名字原文
                t.nLen = n - m_nPos;                      // 20261031 ZJH 长度
                m_nPos = n;          // 20261031 ZJH 前进到名字后面
            } else if (!lexOperator(&t, pErr)) {          // 20261031 ZJH 其余按运算符解析，认不出就出错
                return false;        // 20261031 ZJH 出错停下
            }
            pOut->push_back(t);      // 20261031 ZJH 收下这个词法单元
        }
    }

private:
    QChar peek(int nAhead) const { const int n = m_nPos + nAhead; return n < m_s.size() ? m_s.at(n) : QChar(); }  // 20261031 ZJH 往后看第 n 个字符，越界返回空字符
    // 20261031 ZJH 跳过空格、制表、回车，遇到换行记行号
    void skipSpace() {
        while (m_nPos < m_s.size()) {  // 20261031 ZJH 直到原文末尾
            const QChar c = m_s.at(m_nPos);  // 20261031 ZJH 当前字符
            if (c == QLatin1Char('\n')) { ++m_nPos; ++m_nLine; m_nLineStart = m_nPos; continue; }  // 20261031 ZJH 换行：行号加一，记新行起点
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t') || c == QLatin1Char('\r')) { ++m_nPos; continue; }  // 20261031 ZJH 空白：跳过
            break;
        }
    }
    // 20261031 ZJH 记一处词法错误：位置取词法单元的，标成配置错
    static void fail(Error* pErr, const Token& t, const QString& strMsg) {
        if (!pErr) return;  // 20261031 ZJH 调用方不要错误详情
        pErr->nLine = t.nLine;  // 20261031 ZJH 行
        pErr->nCol = t.nCol;    // 20261031 ZJH 列
        pErr->strMessage = strMsg;  // 20261031 ZJH 原因
        pErr->bConfig = true;   // 语法错：要改表达式
    }
    // 20260929 ZJH 数：[0-9]* ('.' [0-9]*)? ([eE] [+-]? [0-9]+)?；有 e 却没指数数字算写错
    bool lexNumber(Token* pT, Error* pErr) {
        int n = m_nPos;  // 20261031 ZJH 数字的结尾下标
        while (n < m_s.size() && isAsciiDigit(m_s.at(n))) ++n;  // 20261031 ZJH 整数部分
        if (n < m_s.size() && m_s.at(n) == QLatin1Char('.')) {  // 20261031 ZJH 有小数点
            ++n;         // 20261031 ZJH 跳过小数点
            while (n < m_s.size() && isAsciiDigit(m_s.at(n))) ++n;  // 20261031 ZJH 小数部分
        }
        if (n < m_s.size() && (m_s.at(n) == QLatin1Char('e') || m_s.at(n) == QLatin1Char('E'))) {  // 20261031 ZJH 有指数
            int k = n + 1;  // 20261031 ZJH 指数部分的扫描下标
            if (k < m_s.size() && (m_s.at(k) == QLatin1Char('+') || m_s.at(k) == QLatin1Char('-'))) ++k;  // 20261031 ZJH 可选的正负号
            const int nDigits = k;  // 20261031 ZJH 记下指数数字开始的位置
            while (k < m_s.size() && isAsciiDigit(m_s.at(k))) ++k;  // 20261031 ZJH 指数数字
            if (k == nDigits) { fail(pErr, *pT, QCoreApplication::translate("Expr", "数写错了：「%1」（指数后面要有数字）").arg(m_s.mid(m_nPos, k - m_nPos))); return false; }  // 20261031 ZJH 指数后面没有数字：写错了
            n = k;                  // 20261031 ZJH 指数部分并进来
        }
        bool bOk = false;           // 20261031 ZJH 转换成不成
        const double d = QStringView(m_s).mid(m_nPos, n - m_nPos).toDouble(&bOk);   // C 口径（不看区域设置）
        if (!bOk) { fail(pErr, *pT, QCoreApplication::translate("Expr", "数写错了：「%1」").arg(m_s.mid(m_nPos, n - m_nPos))); return false; }  // 20261031 ZJH 转不成数：写错了
        pT->tok = Tok::Num;         // 20261031 ZJH 种类：数
        pT->dNum = d;               // 20261031 ZJH 数值
        pT->nLen = n - m_nPos;      // 20261031 ZJH 长度
        m_nPos = n;                 // 20261031 ZJH 前进到数后面
        return true;                // 20261031 ZJH 解析成功
    }
    // 20260929 ZJH 文字：两种引号；转义 \\ \" \' \n \t，别的「\x」原样留着（正则里的 \d 不用写两遍）；不许跨行
    bool lexString(Token* pT, Error* pErr) {
        const QChar q = m_s.at(m_nPos);  // 20261031 ZJH 开头的引号，结尾要配同一种
        QString strVal;                  // 20261031 ZJH 转义后的文字值
        int n = m_nPos + 1;              // 20261031 ZJH 从引号后面开始扫
        while (true) {                   // 20261031 ZJH 一直扫到配对的引号
            if (n >= m_s.size() || m_s.at(n) == QLatin1Char('\n')) {  // 20261031 ZJH 到头或遇到换行：文字没收尾
                fail(pErr, *pT, QCoreApplication::translate("Expr", "文字没收尾：从这里开始的 %1 没有配对的另一半（文字不能跨行）").arg(q));  // 20261031 ZJH 报错：从哪个引号开始没配对
                return false;            // 20261031 ZJH 出错
            }
            const QChar c = m_s.at(n);   // 20261031 ZJH 当前字符
            if (c == q) { ++n; break; }  // 20261031 ZJH 配对的引号：文字结束
            if (c == QLatin1Char('\\') && n + 1 < m_s.size()) {  // 20261031 ZJH 反斜杠且后面还有字符：转义
                const QChar e = m_s.at(n + 1);                   // 20261031 ZJH 被转义的字符
                if (e == QLatin1Char('n')) strVal += QLatin1Char('\n');  // 20261031 ZJH 换行转义
                else if (e == QLatin1Char('t')) strVal += QLatin1Char('\t');  // 20261031 ZJH 制表转义
                else if (e == QLatin1Char('\\') || e == QLatin1Char('"') || e == QLatin1Char('\'')) strVal += e;  // 20261031 ZJH 反斜杠与两种引号：去掉反斜杠留字符本身
                else { strVal += QLatin1Char('\\'); strVal += e; }            // 20261031 ZJH 别的转义原样保留反斜杠（正则里的写法不用写两遍）
                n += 2;  // 20261031 ZJH 跳过反斜杠与被转义的字符
                continue;
            }
            strVal += c;  // 20261031 ZJH 普通字符原样收下
            ++n;          // 20261031 ZJH 下一个字符
        }
        pT->tok = Tok::Str;  // 20261031 ZJH 种类：文字
        pT->strText = strVal;  // 20261031 ZJH 转义后的值
        pT->nLen = n - m_nPos;  // 20261031 ZJH 长度含两个引号
        m_nPos = n;             // 20261031 ZJH 前进到文字后面
        return true;            // 20261031 ZJH 解析成功
    }
    // 20260929 ZJH 引用：{ … }，里面不许换行、不许再有花括号
    bool lexRef(Token* pT, Error* pErr) {
        int n = m_nPos + 1;  // 20261031 ZJH 从左花括号后面开始找右花括号
        while (n < m_s.size() && m_s.at(n) != QLatin1Char('}')) {  // 20261031 ZJH 扫到右花括号或原文末尾
            if (m_s.at(n) == QLatin1Char('\n')) break;             // 20261031 ZJH 遇到换行：停，下面按缺右花括号报
            if (m_s.at(n) == QLatin1Char('{')) { fail(pErr, *pT, QCoreApplication::translate("Expr", "引用里不能再有花括号")); return false; }  // 20261031 ZJH 里面又出现左花括号：报错
            ++n;  // 20261031 ZJH 下一个字符
        }
        if (n >= m_s.size() || m_s.at(n) != QLatin1Char('}')) { fail(pErr, *pT, QCoreApplication::translate("Expr", "引用缺右花括号：要写成 {节点.字段}")); return false; }  // 20261031 ZJH 没找到右花括号：报错
        QString strErr;  // 20261031 ZJH 拆引用的错误原因
        if (!splitRef(m_s.mid(m_nPos + 1, n - m_nPos - 1), &pT->strNode, &pT->strField, &strErr)) { fail(pErr, *pT, strErr); return false; }                  // 20261031 ZJH 拆成节点与字段，不合规就报错
        pT->tok = Tok::Ref;  // 20261031 ZJH 种类：引用
        pT->nLen = n + 1 - m_nPos;  // 20261031 ZJH 长度含两个花括号
        m_nPos = n + 1;             // 20261031 ZJH 前进到右花括号后面
        return true;                // 20261031 ZJH 解析成功
    }
    // 20261031 ZJH 运算符与括号：先看两个字符的写法，再看一个字符的
    bool lexOperator(Token* pT, Error* pErr) {
        const QChar c = m_s.at(m_nPos);  // 20261031 ZJH 当前字符
        const QChar c2 = peek(1);        // 20261031 ZJH 下一个字符，判断两字符运算符用
        auto one = [&](Tok tok) { pT->tok = tok; pT->nLen = 1; m_nPos += 1; return true; };  // 20261031 ZJH 收一个单字符运算符
        auto two = [&](Tok tok) { pT->tok = tok; pT->nLen = 2; m_nPos += 2; return true; };  // 20261031 ZJH 收一个双字符运算符
        switch (c.unicode()) {           // 20261031 ZJH 按当前字符分派
            case '(': return one(Tok::LParen);  // 20261031 ZJH 左圆括号
            case ')': return one(Tok::RParen);  // 20261031 ZJH 右圆括号
            case '[': return one(Tok::LBracket);  // 20261031 ZJH 左方括号（下标）
            case ']': return one(Tok::RBracket);  // 20261031 ZJH 右方括号
            case ',': return one(Tok::Comma);     // 20261031 ZJH 逗号（函数参数分隔）
            case '+': return one(Tok::Plus);      // 20261031 ZJH 加
            case '-': return one(Tok::Minus);     // 20261031 ZJH 减或负号
            case '*': return one(Tok::Star);      // 20261031 ZJH 乘
            case '/': return one(Tok::Slash);     // 20261031 ZJH 除
            case '%': return one(Tok::Percent);   // 20261031 ZJH 取余
            case '^': return one(Tok::Caret);     // 20261031 ZJH 乘方
            case '<': return c2 == QLatin1Char('=') ? two(Tok::Le) : one(Tok::Lt);  // 20261031 ZJH 小于或小于等于
            case '>': return c2 == QLatin1Char('=') ? two(Tok::Ge) : one(Tok::Gt);  // 20261031 ZJH 大于或大于等于
            case '!': return c2 == QLatin1Char('=') ? two(Tok::Ne) : one(Tok::Bang);  // 20261031 ZJH 不等于或逻辑非
            case '=':  // 20261031 ZJH 只认双等号
                if (c2 == QLatin1Char('=')) return two(Tok::EqEq);                    // 20261031 ZJH 两个等号：相等比较
                fail(pErr, *pT, QCoreApplication::translate("Expr", "比较相等要写 ==（一个 = 不是比较）"));  // 20261031 ZJH 单个等号不是比较：报错
                return false;  // 20261031 ZJH 出错
            case '&':          // 20261031 ZJH 只认双与号
                if (c2 == QLatin1Char('&')) return two(Tok::AndAnd);  // 20261031 ZJH 两个与号：并且
                fail(pErr, *pT, QCoreApplication::translate("Expr", "「并且」要写 &&"));  // 20261031 ZJH 单个与号：报错
                return false;  // 20261031 ZJH 出错
            case '|':          // 20261031 ZJH 只认双竖线
                if (c2 == QLatin1Char('|')) return two(Tok::OrOr);                  // 20261031 ZJH 两个竖线：或者
                fail(pErr, *pT, QCoreApplication::translate("Expr", "「或者」要写 ||"));  // 20261031 ZJH 单个竖线：报错
                return false;  // 20261031 ZJH 出错
            default:           // 20261031 ZJH 其余字符都不认识
                break;
        }
        fail(pErr, *pT, QCoreApplication::translate("Expr", "认不得的字符「%1」（引用要写成 {节点.字段}，文字要加引号）").arg(c));  // 20261031 ZJH 报认不得的字符，并提示引用与文字的写法
        return false;  // 20261031 ZJH 出错
    }

    const QString& m_s;     // 20261031 ZJH 原文（引用，词法器只活在编译期间）
    int m_nPos = 0;         // 当前下标
    int m_nLine = 1;        // 当前行
    int m_nLineStart = 0;   // 当前行首的下标（算列用）
};

// 20260929 ZJH 函数表：名字 → 编号与参数个数（nMax < 0 = 不限）
struct FuncSpec { const char* szName; Func func; int nMin; int nMax; };
const FuncSpec kFuncs[] = {  // 20261031 ZJH 内建函数表：名字、编号、参数个数下限与上限
    {"abs", Func::Abs, 1, 1}, {"sqrt", Func::Sqrt, 1, 1}, {"round", Func::Round, 1, 2},  // 20261031 ZJH abs、sqrt 各一个参数，round 一到两个
    {"min", Func::Min, 1, -1}, {"max", Func::Max, 1, -1}, {"sum", Func::Sum, 1, -1}, {"avg", Func::Avg, 1, -1},
    {"count", Func::Count, 1, 1}, {"contains", Func::Contains, 2, 2}, {"regex", Func::Regex, 2, 2},
};
// 20261031 ZJH 按名字查内建函数，找不到返回空
const FuncSpec* findFunc(const QString& strName) {
    for (const FuncSpec& f : kFuncs) if (strName == QLatin1String(f.szName)) return &f;  // 20261031 ZJH 逐个比名字
    return nullptr;  // 20261031 ZJH 不是内建函数
}
}  // namespace

// ============================== 语法 ==============================
// 20260929 ZJH 递归下降（优先级由低到高）：|| → && → == != → < <= > >= → + - → * / % → 一元 - ! → ^（右结合）→ 后缀 [k] → 原子
class Parser {
public:
    Parser(const QString& strText, const std::vector<Token>& toks, Program* pProg) : m_strText(strText), m_toks(toks), m_pProg(pProg) {}  // 20261031 ZJH 记下原文、词法单元表与要填的程序

    // 20261031 ZJH 解析整条表达式：成功时填根节点与原文，并标出列表处的引用
    bool parse(Error* pErr) {
        if (cur().tok == Tok::End) {   // 空的 / 只有空白：指到开头（结束符的位置在空白之后，指那里反而让人找不着）
            Token t0;                  // 20261031 ZJH 空位置的词法单元，位置指到开头
            fail(t0, QCoreApplication::translate("Expr", "表达式是空的"));  // 20261031 ZJH 报「表达式是空的」
            *pErr = m_err;             // 20261031 ZJH 交出错误
            return false;              // 20261031 ZJH 失败
        }
        const int nRoot = parseOr();   // 20261031 ZJH 从最低优先级开始解析
        if (nRoot < 0) { *pErr = m_err; return false; }  // 20261031 ZJH 子表达式出错：交出错误
        if (cur().tok != Tok::End) {                     // 20261031 ZJH 解析完还没到结尾：多出来的东西
            fail(cur(), QCoreApplication::translate("Expr", "多出来的「%1」（前面已经是一个完整的表达式；两段之间少了运算符？）").arg(m_strText.mid(cur().nPos, cur().nLen)));  // 20261031 ZJH 报多出来的原文
            *pErr = m_err;  // 20261031 ZJH 交出错误
            return false;   // 20261031 ZJH 失败
        }
        m_pProg->m_nRoot = nRoot;  // 20261031 ZJH 记根节点
        m_pProg->m_strText = m_strText;  // 20261031 ZJH 记原文
        markListContexts();   // 20260929 ZJH P5c
        return true;          // 20261031 ZJH 解析成功
    }

private:
    const Token& cur() const { return m_toks[static_cast<size_t>(m_nTok)]; }  // 20261031 ZJH 当前词法单元
    void advance() { if (cur().tok != Tok::End) ++m_nTok; }                   // 20261031 ZJH 前进一个（停在结束标记上不再走）
    // 20261031 ZJH 记一处语法错误，只记第一处，返回 -1 便于直接 return
    int fail(const Token& t, const QString& strMsg) {
        if (m_err.strMessage.isEmpty()) { m_err.nLine = t.nLine; m_err.nCol = t.nCol; m_err.strMessage = strMsg; m_err.bConfig = true; }   // 语法错：要改表达式
        return -1;  // 20261031 ZJH -1 = 解析失败
    }
    // 20261031 ZJH 节点追加进扁平表，返回它的下标
    int addNode(Node n) {
        m_pProg->m_vecNodes.push_back(std::move(n));  // 20261031 ZJH 追加
        return static_cast<int>(m_pProg->m_vecNodes.size()) - 1;  // 20261031 ZJH 新节点的下标
    }
    // 20261031 ZJH 造一个二元或一元运算节点，位置取运算符的
    int binary(Op op, const Token& t, int a, int b) {
        Node n;  // 20261031 ZJH 新节点
        n.op = op;  // 20261031 ZJH 运算种类
        n.nLine = t.nLine;  // 20261031 ZJH 行
        n.nCol = t.nCol;    // 20261031 ZJH 列
        n.a = a;            // 20261031 ZJH 左子节点（一元时的操作数）
        n.b = b;            // 20261031 ZJH 右子节点，一元时为 -1
        return addNode(std::move(n));  // 20261031 ZJH 加进节点表
    }
    // 20260929 ZJH 左结合的一层：next() 解析更紧的一层，ops 里的运算符把它们串起来
    template <typename NextFn>
    int leftAssoc(NextFn next, std::initializer_list<std::pair<Tok, Op>> ops) {
        int a = next();  // 20261031 ZJH 先解析左边
        if (a < 0) return -1;  // 20261031 ZJH 左边出错
        while (true) {         // 20261031 ZJH 一路吃掉同层的运算符
            Op op = Op::Num;   // 20261031 ZJH 命中的运算种类
            bool bHit = false;  // 20261031 ZJH 当前词法单元是不是本层的运算符
            for (const auto& [tok, o] : ops) if (cur().tok == tok) { op = o; bHit = true; break; }  // 20261031 ZJH 在本层运算符表里找
            if (!bHit) return a;  // 20261031 ZJH 不是本层运算符：本层结束
            const Token t = cur();  // 20261031 ZJH 记下运算符位置
            advance();              // 20261031 ZJH 吃掉运算符
            const int b = next();   // 20261031 ZJH 解析右边
            if (b < 0) return -1;   // 20261031 ZJH 右边出错
            a = binary(op, t, a, b);  // 20261031 ZJH 左结合：已有结果作为新的左边
        }
    }
    // 20260929 ZJH P5c：标出「列表处」的引用——汇总函数（min max sum avg count）的直接参数、下标的被取者，与求值时按列表取回的口径一致；
    // 括号不产生节点，所以 count(({A.x})) 也算直接参数；sum({A.x} + 1) 里的引用在加法里，是标量处
    void markListContexts() {
        const auto fnMark = [this](int idx) {  // 20261031 ZJH 节点是引用就把它标成列表处
            const Node& n = m_pProg->m_vecNodes[static_cast<size_t>(idx)];  // 20261031 ZJH 被标的节点
            if (n.op == Op::Ref) m_pProg->m_vecRefs[n.nRef].bListOk = true;  // 20261031 ZJH 引用节点：在引用表里标上
        };
        // 20261031 ZJH 扫一遍节点表，找下标与汇总函数
        for (const Node& n : m_pProg->m_vecNodes) {
            if (n.op == Op::Index) {  // 20261031 ZJH 下标：被取者是列表处
                fnMark(n.a);          // 20261031 ZJH 标被取者
            } else if (n.op == Op::Call && (n.func == Func::Min || n.func == Func::Max || n.func == Func::Sum || n.func == Func::Avg || n.func == Func::Count)) {  // 20261031 ZJH 汇总函数：直接参数是列表处
                for (int nArg : n.vecArgs) fnMark(nArg);  // 20261031 ZJH 逐个参数标
            }
        }
    }
    int parseOr() { return leftAssoc([this] { return parseAnd(); }, {{Tok::OrOr, Op::Or}}); }  // 20261031 ZJH 或：最低优先级
    int parseAnd() { return leftAssoc([this] { return parseEquality(); }, {{Tok::AndAnd, Op::And}}); }  // 20261031 ZJH 并且
    int parseEquality() { return leftAssoc([this] { return parseRelational(); }, {{Tok::EqEq, Op::Eq}, {Tok::Ne, Op::Ne}}); }  // 20261031 ZJH 相等与不等
    int parseRelational() {  // 20261031 ZJH 大小比较
        return leftAssoc([this] { return parseAdditive(); }, {{Tok::Lt, Op::Lt}, {Tok::Le, Op::Le}, {Tok::Gt, Op::Gt}, {Tok::Ge, Op::Ge}});  // 20261031 ZJH 小于、小于等于、大于、大于等于
    }
    int parseAdditive() { return leftAssoc([this] { return parseTerm(); }, {{Tok::Plus, Op::Add}, {Tok::Minus, Op::Sub}}); }                 // 20261031 ZJH 加减
    int parseTerm() { return leftAssoc([this] { return parseUnary(); }, {{Tok::Star, Op::Mul}, {Tok::Slash, Op::Div}, {Tok::Percent, Op::Mod}}); }  // 20261031 ZJH 乘、除、取余
    // 20260929 ZJH 一元比乘方松：-2^2 = -(2^2)；乘方的右边可以带负号：2^-1
    int parseUnary() {
        if (cur().tok == Tok::Minus || cur().tok == Tok::Bang) {  // 20261031 ZJH 负号或逻辑非开头
            const Token t = cur();  // 20261031 ZJH 记下运算符位置
            advance();              // 20261031 ZJH 吃掉运算符
            const int a = parseUnary();  // 20261031 ZJH 操作数可以再带一元运算符
            if (a < 0) return -1;        // 20261031 ZJH 操作数出错
            return binary(t.tok == Tok::Minus ? Op::Neg : Op::Not, t, a, -1);  // 20261031 ZJH 负号造取负节点，否则造逻辑非节点
        }
        return parsePower();             // 20261031 ZJH 没有一元运算符：往下解析乘方
    }
    // 20260929 ZJH 乘方右结合：2^3^2 = 2^(3^2)
    int parsePower() {
        const int a = parsePostfix();  // 20261031 ZJH 先解析底数
        if (a < 0) return -1;          // 20261031 ZJH 底数出错
        if (cur().tok != Tok::Caret) return a;  // 20261031 ZJH 后面不是乘方号：就是底数本身
        const Token t = cur();                  // 20261031 ZJH 记下乘方号位置
        advance();                     // 20261031 ZJH 吃掉乘方号
        const int b = parseUnary();    // 20261031 ZJH 指数按一元解析：可带负号，并实现右结合
        if (b < 0) return -1;          // 20261031 ZJH 指数出错
        return binary(Op::Pow, t, a, b);  // 20261031 ZJH 造乘方节点
    }
    // 20261031 ZJH 后缀：原子后面可以接任意个下标
    int parsePostfix() {
        int a = parsePrimary();           // 20261031 ZJH 先解析原子
        if (a < 0) return -1;             // 20261031 ZJH 原子出错
        while (cur().tok == Tok::LBracket) {  // 20261031 ZJH 每遇到一个左方括号接一个下标
            const Token t = cur();            // 20261031 ZJH 记下左方括号位置
            advance();                        // 20261031 ZJH 吃掉左方括号
            const int b = parseOr();          // 20261031 ZJH 下标是一个完整表达式
            if (b < 0) return -1;             // 20261031 ZJH 下标出错
            if (cur().tok != Tok::RBracket) return fail(cur(), QCoreApplication::translate("Expr", "下标缺右方括号 ]"));  // 20261031 ZJH 缺右方括号：报错
            advance();                        // 20261031 ZJH 吃掉右方括号
            a = binary(Op::Index, t, a, b);   // 20261031 ZJH 造下标节点
        }
        return a;  // 20261031 ZJH 返回后缀表达式的节点
    }
    // 20261031 ZJH 原子：数、文字、引用、真假、函数调用、括号
    int parsePrimary() {
        const Token t = cur();  // 20261031 ZJH 当前词法单元
        Node n;                 // 20261031 ZJH 要造的节点
        n.nLine = t.nLine;      // 20261031 ZJH 行
        n.nCol = t.nCol;        // 20261031 ZJH 列
        switch (t.tok) {        // 20261031 ZJH 按词法单元种类分派
            case Tok::Num:      // 20261031 ZJH 数字面量
                advance();      // 20261031 ZJH 吃掉
                n.op = Op::Num;  // 20261031 ZJH 种类：数
                n.dNum = t.dNum;  // 20261031 ZJH 数值
                return addNode(std::move(n));  // 20261031 ZJH 加进节点表
            case Tok::Str:                     // 20261031 ZJH 文字字面量
                advance();                     // 20261031 ZJH 吃掉
                n.op = Op::Text;               // 20261031 ZJH 种类：文字
                n.strText = t.strText;         // 20261031 ZJH 转义后的文字
                return addNode(std::move(n));  // 20261031 ZJH 加进节点表
            case Tok::Ref: {                   // 20261031 ZJH 引用：登记进引用表，节点按下标指过去
                advance();                     // 20261031 ZJH 吃掉
                Reference ref;                 // 20261031 ZJH 新登记的引用
                ref.strNode = t.strNode;       // 20261031 ZJH 节点名
                ref.strField = t.strField;     // 20261031 ZJH 字段名
                ref.strKey = t.strNode + QLatin1Char('.') + t.strField;  // 20261031 ZJH 结果表键编译时就拼好
                ref.nStart = t.nPos;           // 20261031 ZJH 在原文里的起点（左花括号）
                ref.nLength = t.nLen;          // 20261031 ZJH 长度含两个花括号
                m_pProg->m_vecRefs.push_back(ref);                       // 20261031 ZJH 登记
                n.op = Op::Ref;                // 20261031 ZJH 种类：引用
                n.nRef = static_cast<int>(m_pProg->m_vecRefs.size()) - 1;  // 20261031 ZJH 指向刚登记的那一项
                return addNode(std::move(n));  // 20261031 ZJH 加进节点表
            }
            case Tok::LParen: {                // 20261031 ZJH 括号：括号本身不产生节点
                advance();                     // 20261031 ZJH 吃掉左括号
                const int a = parseOr();       // 20261031 ZJH 括号里是一个完整表达式
                if (a < 0) return -1;          // 20261031 ZJH 括号里出错
                if (cur().tok != Tok::RParen) return fail(cur(), QCoreApplication::translate("Expr", "缺右括号 )"));  // 20261031 ZJH 缺右括号：报错
                advance();                     // 20261031 ZJH 吃掉右括号
                return a;                      // 20261031 ZJH 直接返回括号里的节点
            }
            case Tok::Ident: {                 // 20261031 ZJH 名字：真假字面量或函数调用
                if (t.strText == QLatin1String("true") || t.strText == QLatin1String("false")) {  // 20261031 ZJH true 或 false
                    advance();                 // 20261031 ZJH 吃掉
                    n.op = Op::Bool;           // 20261031 ZJH 种类：真假
                    n.bVal = t.strText == QLatin1String("true");  // 20261031 ZJH 是不是 true
                    return addNode(std::move(n));                 // 20261031 ZJH 加进节点表
                }
                advance();  // 20261031 ZJH 吃掉函数名
                if (cur().tok != Tok::LParen)                     // 20261031 ZJH 后面不是左括号：既不是函数也不是真假
                    return fail(t, QCoreApplication::translate("Expr", "认不得「%1」：引用要写成 {节点.字段}，函数要带括号，文字要加引号").arg(t.strText));
                const FuncSpec* pSpec = findFunc(t.strText);      // 20261031 ZJH 按名字查内建函数
                if (!pSpec) return fail(t, QCoreApplication::translate("Expr", "没有函数 %1（能用的：abs sqrt round min max sum avg count contains regex）").arg(t.strText));  // 20261031 ZJH 没有这个函数：报错并列出能用的
                advance();   // 左括号
                std::vector<int> vecArgs;  // 20261031 ZJH 参数节点下标
                if (cur().tok != Tok::RParen) {  // 20261031 ZJH 不是空参数表
                    while (true) {               // 20261031 ZJH 逐个解析参数，逗号分隔
                        const int a = parseOr();  // 20261031 ZJH 一个参数是一个完整表达式
                        if (a < 0) return -1;     // 20261031 ZJH 参数出错
                        vecArgs.push_back(a);     // 20261031 ZJH 收下
                        if (cur().tok == Tok::Comma) { advance(); continue; }  // 20261031 ZJH 有逗号：接着读下一个参数
                        break;
                    }
                }
                if (cur().tok != Tok::RParen) return fail(cur(), QCoreApplication::translate("Expr", "%1( 缺右括号 )").arg(t.strText));  // 20261031 ZJH 缺右括号：报错
                advance();  // 20261031 ZJH 吃掉右括号
                const int nArgs = static_cast<int>(vecArgs.size());  // 20261031 ZJH 实际给了几个参数
                if (nArgs < pSpec->nMin || (pSpec->nMax >= 0 && nArgs > pSpec->nMax)) {  // 20261031 ZJH 参数个数不在函数要求的范围里
                    QString strNeed;  // 20261031 ZJH 「要几个」的写法
                    if (pSpec->nMax < 0) return fail(t, QCoreApplication::translate("Expr", "%1 至少要 %2 个参数").arg(t.strText).arg(pSpec->nMin));  // 20261031 ZJH 不限上限：报至少要几个
                    strNeed = pSpec->nMin == pSpec->nMax ? QString::number(pSpec->nMin) : QCoreApplication::translate("Expr", "%1 或 %2").arg(pSpec->nMin).arg(pSpec->nMax);  // 20261031 ZJH 上下限相同写一个数，否则写「a 或 b」
                    return fail(t, QCoreApplication::translate("Expr", "%1 要 %2 个参数，给了 %3 个").arg(t.strText, strNeed).arg(nArgs));              // 20261031 ZJH 报要几个、给了几个
                }
                n.op = Op::Call;  // 20261031 ZJH 种类：函数调用
                n.func = pSpec->func;  // 20261031 ZJH 哪个函数
                n.strText = t.strText;  // 20261031 ZJH 函数名，报错用
                n.vecArgs = std::move(vecArgs);  // 20261031 ZJH 参数节点下标
                return addNode(std::move(n));    // 20261031 ZJH 加进节点表
            }
            default:  // 20261031 ZJH 其余词法单元都不能开头一个值
                break;
        }
        return fail(t, QCoreApplication::translate("Expr", "这里缺一个值（数、文字、引用、函数或括号）"));  // 20261031 ZJH 这里缺一个值：报错
    }

    const QString&            m_strText;  // 20261031 ZJH 原文
    const std::vector<Token>& m_toks;     // 20261031 ZJH 词法单元表
    Program*                  m_pProg;    // 20261031 ZJH 要填的程序
    int                       m_nTok = 0;  // 20261031 ZJH 当前词法单元下标
    Error                     m_err;       // 20261031 ZJH 第一处语法错误
};

// 20261031 ZJH 编译：词法 → 语法 → 程序，语法错返回空并说明位置
ProgramPtr compile(const QString& strText, Error* pErr) {
    Error err;  // 20261031 ZJH 错误详情
    std::vector<Token> toks;                     // 20261031 ZJH 词法单元表
    if (!Lexer(strText).run(&toks, &err)) { if (pErr) *pErr = err; return nullptr; }  // 20261031 ZJH 词法出错：交出错误，返回空
    auto pProg = std::make_shared<Program>();    // 20261031 ZJH 新程序
    Parser parser(strText, toks, pProg.get());   // 原文由 Parser（友元）写进程序
    if (!parser.parse(&err)) { if (pErr) *pErr = err; return nullptr; }               // 20261031 ZJH 语法出错：交出错误，返回空
    return pProg;  // 20261031 ZJH 编译成功
}

// ============================== 求值 ==============================
namespace {
// 20260929 ZJH 求值时引用要的形态：标量处（一个值）或列表处（汇总函数的参数、下标的被取者）
enum class Want { Scalar, List };

// 20261031 ZJH 求值器：按节点表递归求值，引用值经回调取
class Evaluator {
public:
    // 20261031 ZJH 记下节点表、引用表、取值回调与错误出参
    Evaluator(const std::vector<Node>& nodes, const QVector<Reference>& refs, const Resolver& fn, Error* pErr)
        : m_nodes(nodes), m_refs(refs), m_fn(fn), m_pErr(pErr) {}

    // 20261031 ZJH 求一个节点的值，want 说明引用在标量处还是列表处
    EvalStatus eval(int idx, Want want, Value* pOut) {
        const Node& n = m_nodes[static_cast<size_t>(idx)];  // 20261031 ZJH 当前节点
        switch (n.op) {  // 20261031 ZJH 按运算种类分派
            case Op::Num: *pOut = Value::number(n.dNum); return EvalStatus::Ok;  // 20261031 ZJH 数字面量
            case Op::Bool: *pOut = Value::boolean(n.bVal); return EvalStatus::Ok;  // 20261031 ZJH 真假字面量
            case Op::Text: *pOut = Value::text(n.strText); return EvalStatus::Ok;  // 20261031 ZJH 文字字面量
            case Op::Ref: return evalRef(n, want, pOut);  // 20261031 ZJH 引用：按处境取一个值或一串
            case Op::Neg: {  // 20261031 ZJH 取负
                Value v;     // 20261031 ZJH 操作数的值
                const EvalStatus st = eval(n.a, Want::Scalar, &v);  // 20261031 ZJH 操作数按标量求
                if (st != EvalStatus::Ok) return st;                // 20261031 ZJH 不是正常值（出错或不适用）原样上交
                if (v.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "负号要数"));  // 20261031 ZJH 不是数：配置错
                *pOut = Value::number(-v.dNum);                     // 20261031 ZJH 取负
                return EvalStatus::Ok;  // 20261031 ZJH 成功
            }
            case Op::Not: {             // 20261031 ZJH 逻辑非
                Value v;                // 20261031 ZJH 操作数的值
                const EvalStatus st = eval(n.a, Want::Scalar, &v);  // 20261031 ZJH 操作数按标量求
                if (st != EvalStatus::Ok) return st;                // 20261031 ZJH 不是正常值原样上交
                if (v.kind != ValueKind::Bool) return failConfig(n, QCoreApplication::translate("Expr", "「!」要真假"));  // 20261031 ZJH 不是真假：配置错
                *pOut = Value::boolean(!v.bVal);                    // 20261031 ZJH 取反
                return EvalStatus::Ok;  // 20261031 ZJH 成功
            }
            case Op::And:               // 20261031 ZJH 并且
            case Op::Or: return evalLogic(n, pOut);  // 20261031 ZJH 或者：两者都走短路求值
            case Op::Index: return evalIndex(n, pOut);  // 20261031 ZJH 下标
            case Op::Call: return evalCall(n, pOut);    // 20261031 ZJH 函数调用
            default: return evalBinary(n, pOut);        // 20261031 ZJH 其余都是二元运算
        }
    }

private:
    // 20260929 ZJH fail = 数据问题（这一件的数据：除以 0、缺值、越界……）；failConfig = 配置错（要改规则：类型不对、多值进标量……）
    EvalStatus fail(const Node& n, const QString& strMsg, bool bConfig = false) {
        if (m_pErr) { m_pErr->nLine = n.nLine; m_pErr->nCol = n.nCol; m_pErr->strMessage = strMsg; m_pErr->bConfig = bConfig; }  // 20261031 ZJH 写位置、原因与是否配置错
        return EvalStatus::Error;  // 20261031 ZJH 求值出错
    }
    EvalStatus failConfig(const Node& n, const QString& strMsg) { return fail(n, strMsg, true); }  // 20261031 ZJH 配置错（要改规则）
    // 20261031 ZJH 运算符的原文写法，报错用
    static QString opText(Op op) {
        switch (op) {  // 20261031 ZJH 按运算种类给写法
            case Op::Add: return QStringLiteral("+");  // 20261031 ZJH 加
            case Op::Sub: return QStringLiteral("-");  // 20261031 ZJH 减
            case Op::Mul: return QStringLiteral("*");  // 20261031 ZJH 乘
            case Op::Div: return QStringLiteral("/");  // 20261031 ZJH 除
            case Op::Mod: return QStringLiteral("%");  // 20261031 ZJH 取余
            case Op::Pow: return QStringLiteral("^");  // 20261031 ZJH 乘方
            case Op::Lt: return QStringLiteral("<");   // 20261031 ZJH 小于
            case Op::Le: return QStringLiteral("<=");  // 20261031 ZJH 小于等于
            case Op::Gt: return QStringLiteral(">");   // 20261031 ZJH 大于
            case Op::Ge: return QStringLiteral(">=");  // 20261031 ZJH 大于等于
            case Op::Eq: return QStringLiteral("==");  // 20261031 ZJH 等于
            case Op::Ne: return QStringLiteral("!=");  // 20261031 ZJH 不等于
            case Op::And: return QStringLiteral("&&");  // 20261031 ZJH 并且
            case Op::Or: return QStringLiteral("||");   // 20261031 ZJH 或者
            default: return QString();                  // 20261031 ZJH 其余不会用到
        }
    }
    // 20260929 ZJH 取引用的那一串值：不适用 → Skipped；结果表里没有 → 报错（指到左花括号）
    EvalStatus lookup(const Node& n, QVariantList* pVals) {
        const Reference& ref = m_refs[n.nRef];  // 20261031 ZJH 这个节点指向的引用
        QString strWhy;  // 20261031 ZJH 取不到的原因
        const Lookup lk = m_fn ? m_fn(ref, pVals, &strWhy) : Lookup::Missing;  // 20261031 ZJH 经回调取值，没有回调当缺值
        if (lk == Lookup::Skipped) return EvalStatus::Skipped;                 // 20261031 ZJH 不适用：整条随之不适用
        if (lk == Lookup::Missing) {  // 20261031 ZJH 结果表里没有
            return fail(n, strWhy.isEmpty() ? QCoreApplication::translate("Expr", "结果表里没有 %1（节点还没跑、分支外，或没有这个字段）").arg(ref.strKey) : strWhy);  // 20261031 ZJH 报缺值，回调给了原因就用回调的
        }
        return EvalStatus::Ok;        // 20261031 ZJH 取到了
    }
    // 20260929 ZJH 引用：先按列表取回；标量处要恰好一个值（空 = 缺值，多个 = 要下标或汇总）
    EvalStatus evalRef(const Node& n, Want want, Value* pOut) {
        const Reference& ref = m_refs[n.nRef];  // 20261031 ZJH 这个节点指向的引用
        QVariantList vals;                      // 20261031 ZJH 取回的一串值
        const EvalStatus stLookup = lookup(n, &vals);  // 20261031 ZJH 先取值
        if (stLookup != EvalStatus::Ok) return stLookup;  // 20261031 ZJH 没取到（缺值或不适用）原样上交
        if (want == Want::Scalar) {                       // 20261031 ZJH 标量处：要恰好一个值
            if (vals.isEmpty()) return fail(n, QCoreApplication::translate("Expr", "{%1} 缺值（结果表里这一项是空的）").arg(ref.strKey));  // 20261031 ZJH 空：缺值（数据问题）
            if (vals.size() > 1) {                        // 20261031 ZJH 多个值：要下标或汇总
                return failConfig(n, QCoreApplication::translate("Expr", "{%1} 有 %2 个值：用 [k] 取第几个，或 min / max / sum / avg / count 汇总").arg(ref.strKey).arg(vals.size()));  // 20261031 ZJH 配置错：提示用下标或汇总函数
            }
            QString strErr;  // 20261031 ZJH 转换失败的原因
            if (!valueFromVariant(vals.first(), pOut, &strErr)) return failConfig(n, QCoreApplication::translate("Expr", "{%1} 的值%2").arg(ref.strKey, strErr));            // 20261031 ZJH 转成表达式的值，类型不认是配置错
            return EvalStatus::Ok;  // 20261031 ZJH 成功
        }
        std::vector<Value> vec;     // 20261031 ZJH 列表处：逐个转换
        vec.reserve(static_cast<size_t>(vals.size()));  // 20261031 ZJH 预留空间
        for (const QVariant& v : vals) {                // 20261031 ZJH 逐个值转换
            Value e;                // 20261031 ZJH 转换后的元素
            QString strErr;         // 20261031 ZJH 转换失败的原因
            if (!valueFromVariant(v, &e, &strErr)) return failConfig(n, QCoreApplication::translate("Expr", "{%1} 的值%2").arg(ref.strKey, strErr));  // 20261031 ZJH 类型不认：配置错
            vec.push_back(std::move(e));  // 20261031 ZJH 收下
        }
        *pOut = Value::list(std::move(vec));  // 20261031 ZJH 整串作为列表交回
        return EvalStatus::Ok;                // 20261031 ZJH 成功
    }
    // 20260929 ZJH && || 短路：左边定了结果就不求右边（右边里的错误与「不适用」都不算）
    EvalStatus evalLogic(const Node& n, Value* pOut) {
        Value a;  // 20261031 ZJH 左边的值
        EvalStatus st = eval(n.a, Want::Scalar, &a);  // 20261031 ZJH 左边按标量求
        if (st != EvalStatus::Ok) return st;          // 20261031 ZJH 不是正常值原样上交
        if (a.kind != ValueKind::Bool) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是真假").arg(opText(n.op)));  // 20261031 ZJH 左边不是真假：配置错
        if (n.op == Op::And && !a.bVal) { *pOut = Value::boolean(false); return EvalStatus::Ok; }  // 20261031 ZJH 并且且左边为假：结果为假，不求右边
        if (n.op == Op::Or && a.bVal) { *pOut = Value::boolean(true); return EvalStatus::Ok; }     // 20261031 ZJH 或者且左边为真：结果为真，不求右边
        Value b;  // 20261031 ZJH 右边的值
        st = eval(n.b, Want::Scalar, &b);  // 20261031 ZJH 右边按标量求
        if (st != EvalStatus::Ok) return st;  // 20261031 ZJH 不是正常值原样上交
        if (b.kind != ValueKind::Bool) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是真假").arg(opText(n.op)));  // 20261031 ZJH 右边不是真假：配置错
        *pOut = Value::boolean(b.bVal);       // 20261031 ZJH 结果就是右边的真假
        return EvalStatus::Ok;                // 20261031 ZJH 成功
    }
    // 20260929 ZJH 下标：只有引用的值（列表）能取；下标是 1 起的整数、不许越界
    EvalStatus evalIndex(const Node& n, Value* pOut) {
        Value a;  // 20261031 ZJH 被取者的值
        EvalStatus st = eval(n.a, Want::List, &a);  // 20261031 ZJH 被取者按列表求
        if (st != EvalStatus::Ok) return st;        // 20261031 ZJH 不是正常值原样上交
        if (a.kind != ValueKind::List) return failConfig(n, QCoreApplication::translate("Expr", "只有引用的值能用下标 [k]"));  // 20261031 ZJH 不是列表：只有引用能取下标
        Value k;  // 20261031 ZJH 下标的值
        st = eval(n.b, Want::Scalar, &k);           // 20261031 ZJH 下标按标量求
        if (st != EvalStatus::Ok) return st;        // 20261031 ZJH 不是正常值原样上交
        if (k.kind != ValueKind::Number || !std::isfinite(k.dNum) || k.dNum < 1.0 || std::floor(k.dNum) != k.dNum)  // 20261031 ZJH 下标必须是有限的、不小于 1 的整数
            return failConfig(n, QCoreApplication::translate("Expr", "下标要是 1 起的整数"));
        const double dCount = static_cast<double>(a.vecList.size());  // 20261031 ZJH 列表长度
        if (k.dNum > dCount) return fail(n, QCoreApplication::translate("Expr", "下标 %1 超出（只有 %2 个值）").arg(k.dNum).arg(a.vecList.size()));  // 20261031 ZJH 下标超出个数：数据问题
        *pOut = std::move(a.vecList[static_cast<size_t>(k.dNum) - 1]);  // 20261031 ZJH 下标 1 起，换成 0 起取元素
        return EvalStatus::Ok;  // 20261031 ZJH 成功
    }
    // 20261031 ZJH 二元运算：比较、相等、算术，两边都按标量求
    EvalStatus evalBinary(const Node& n, Value* pOut) {
        Value a;                // 20261031 ZJH 左边的值
        EvalStatus st = eval(n.a, Want::Scalar, &a);  // 20261031 ZJH 左边按标量求
        if (st != EvalStatus::Ok) return st;          // 20261031 ZJH 不是正常值原样上交
        Value b;                // 20261031 ZJH 右边的值
        st = eval(n.b, Want::Scalar, &b);             // 20261031 ZJH 右边按标量求
        if (st != EvalStatus::Ok) return st;          // 20261031 ZJH 不是正常值原样上交
        if (n.op == Op::Eq || n.op == Op::Ne) {       // 20261031 ZJH 相等与不等：三种类型都能比，但两边要同类
            if (a.kind != b.kind) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是同一种（数 / 真假 / 文字）").arg(opText(n.op)));  // 20261031 ZJH 两边类型不同：配置错
            bool bEq = false;  // 20261031 ZJH 相等与否
            if (a.kind == ValueKind::Number) bEq = a.dNum == b.dNum;  // 20261031 ZJH 数：按数值比
            else if (a.kind == ValueKind::Bool) bEq = a.bVal == b.bVal;  // 20261031 ZJH 真假：按真假比
            else bEq = a.strText == b.strText;                        // 20261031 ZJH 文字：按文字比
            *pOut = Value::boolean(n.op == Op::Eq ? bEq : !bEq);      // 20261031 ZJH 不等就取反
            return EvalStatus::Ok;  // 20261031 ZJH 成功
        }
        if (a.kind != ValueKind::Number || b.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是数").arg(opText(n.op)));  // 20261031 ZJH 其余运算两边都要是数
        double d = 0.0;             // 20261031 ZJH 算术结果
        switch (n.op) {             // 20261031 ZJH 按运算种类算
            case Op::Lt: *pOut = Value::boolean(a.dNum < b.dNum); return EvalStatus::Ok;  // 20261031 ZJH 小于
            case Op::Le: *pOut = Value::boolean(a.dNum <= b.dNum); return EvalStatus::Ok;  // 20261031 ZJH 小于等于
            case Op::Gt: *pOut = Value::boolean(a.dNum > b.dNum); return EvalStatus::Ok;   // 20261031 ZJH 大于
            case Op::Ge: *pOut = Value::boolean(a.dNum >= b.dNum); return EvalStatus::Ok;  // 20261031 ZJH 大于等于
            case Op::Add: d = a.dNum + b.dNum; break;  // 20261031 ZJH 加
            case Op::Sub: d = a.dNum - b.dNum; break;  // 20261031 ZJH 减
            case Op::Mul: d = a.dNum * b.dNum; break;  // 20261031 ZJH 乘
            case Op::Div:  // 20261031 ZJH 除
                if (b.dNum == 0.0) return fail(n, QCoreApplication::translate("Expr", "除数为 0"));  // 20261031 ZJH 除数为 0：数据问题
                d = a.dNum / b.dNum;                   // 20261031 ZJH 相除
                break;
            case Op::Mod:  // 20261031 ZJH 取余
                if (b.dNum == 0.0) return fail(n, QCoreApplication::translate("Expr", "除数为 0（取余）"));  // 20261031 ZJH 除数为 0：数据问题
                d = std::fmod(a.dNum, b.dNum);  // 20261031 ZJH 浮点取余
                break;
            case Op::Pow: d = std::pow(a.dNum, b.dNum); break;  // 20261031 ZJH 乘方
            default: return failConfig(n, QCoreApplication::translate("Expr", "内部错误：未知运算"));  // 20261031 ZJH 走不到：防御
        }
        if (!std::isfinite(d)) return fail(n, QCoreApplication::translate("Expr", "「%1」的结果不是有限数").arg(opText(n.op)));  // 20261031 ZJH 结果溢出或非数：数据问题
        *pOut = Value::number(d);  // 20261031 ZJH 交回结果
        return EvalStatus::Ok;     // 20261031 ZJH 成功
    }
    // 20260929 ZJH 汇总函数的参数直接是引用（最常见：max({斑点.面积})）：不经列表值，逐个转成数追加——省一串 Value 的分配（1000 次求值的验收要它）。
    // 报错口径与走 evalRef 那条路一致：转不了的值指到引用，转得了但不是数指到函数
    EvalStatus appendRefNumbers(const Node& nFunc, const Node& nRef, std::vector<double>* pOut) {
        QVariantList vals;  // 20261031 ZJH 引用取回的一串值
        const EvalStatus st = lookup(nRef, &vals);  // 20261031 ZJH 取值
        if (st != EvalStatus::Ok) return st;        // 20261031 ZJH 没取到原样上交
        // 20261031 ZJH 逐个转成数追加
        for (const QVariant& v : vals) {
            Value e;  // 20261031 ZJH 转换后的值
            QString strErr;  // 20261031 ZJH 转换失败的原因
            if (!valueFromVariant(v, &e, &strErr)) return failConfig(nRef, QCoreApplication::translate("Expr", "{%1} 的值%2").arg(m_refs[nRef.nRef].strKey, strErr));  // 20261031 ZJH 类型不认：指到引用
            if (e.kind != ValueKind::Number) return failConfig(nFunc, QCoreApplication::translate("Expr", "%1 只收数").arg(nFunc.strText));  // 20261031 ZJH 不是数：指到函数
            pOut->push_back(e.dNum);  // 20261031 ZJH 追加
        }
        return EvalStatus::Ok;        // 20261031 ZJH 成功
    }
    // 20260929 ZJH 汇总函数的参数：数或列表（展开），元素都要是数
    EvalStatus collectNumbers(const Node& n, std::vector<double>* pOut) {
        // 20261031 ZJH 逐个参数收数
        for (int nArg : n.vecArgs) {
            const Node& nArgNode = m_nodes[static_cast<size_t>(nArg)];  // 20261031 ZJH 这个参数的节点
            if (nArgNode.op == Op::Ref) {  // 20261031 ZJH 参数直接是引用：走省分配的快路径
                const EvalStatus st = appendRefNumbers(n, nArgNode, pOut);  // 20261031 ZJH 逐个追加引用里的数
                if (st != EvalStatus::Ok) return st;                        // 20261031 ZJH 出错原样上交
                continue;
            }
            Value v;  // 20261031 ZJH 参数的值
            const EvalStatus st = eval(nArg, Want::List, &v);  // 20261031 ZJH 按列表处求
            if (st != EvalStatus::Ok) return st;               // 20261031 ZJH 不是正常值原样上交
            if (v.kind == ValueKind::List) {                   // 20261031 ZJH 列表：展开
                // 20261031 ZJH 逐个元素追加
                for (const Value& e : v.vecList) {
                    if (e.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "%1 只收数").arg(n.strText));  // 20261031 ZJH 元素不是数：配置错
                    pOut->push_back(e.dNum);                   // 20261031 ZJH 追加
                }
            } else if (v.kind == ValueKind::Number) {          // 20261031 ZJH 单个数：直接追加
                pOut->push_back(v.dNum);                       // 20261031 ZJH 追加
            } else {  // 20261031 ZJH 其他类型
                return failConfig(n, QCoreApplication::translate("Expr", "%1 只收数").arg(n.strText));  // 20261031 ZJH 不是数：配置错
            }
        }
        if (pOut->empty()) return fail(n, QCoreApplication::translate("Expr", "%1 没有值可算（列表是空的）").arg(n.strText));  // 20261031 ZJH 一个数都没有：数据问题
        return EvalStatus::Ok;  // 20261031 ZJH 成功
    }
    EvalStatus scalarArg(const Node& n, size_t i, Value* pOut) { return eval(n.vecArgs[i], Want::Scalar, pOut); }  // 20261031 ZJH 第 i 个参数按标量求
    // 20261031 ZJH 函数调用：按函数编号分别求
    EvalStatus evalCall(const Node& n, Value* pOut) {
        switch (n.func) {  // 20261031 ZJH 按函数编号分派
            case Func::Abs:  // 20261031 ZJH 绝对值
            case Func::Sqrt: {  // 20261031 ZJH 开方（与绝对值共用参数检查）
                Value x;        // 20261031 ZJH 参数的值
                const EvalStatus st = scalarArg(n, 0, &x);  // 20261031 ZJH 唯一参数按标量求
                if (st != EvalStatus::Ok) return st;        // 20261031 ZJH 不是正常值原样上交
                if (x.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "%1 要数").arg(n.strText));  // 20261031 ZJH 不是数：配置错
                if (n.func == Func::Abs) { *pOut = Value::number(std::fabs(x.dNum)); return EvalStatus::Ok; }                        // 20261031 ZJH 绝对值：直接算
                if (x.dNum < 0.0) return fail(n, QCoreApplication::translate("Expr", "sqrt 不收负数（%1）").arg(x.dNum));                  // 20261031 ZJH 开方不收负数：数据问题
                *pOut = Value::number(std::sqrt(x.dNum));  // 20261031 ZJH 开方
                return EvalStatus::Ok;                     // 20261031 ZJH 成功
            }
            case Func::Round: {  // 20261031 ZJH 四舍五入，第二个参数是小数位数
                Value x;         // 20261031 ZJH 要舍入的数
                EvalStatus st = scalarArg(n, 0, &x);  // 20261031 ZJH 第一个参数按标量求
                if (st != EvalStatus::Ok) return st;  // 20261031 ZJH 不是正常值原样上交
                if (x.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "round 要数"));  // 20261031 ZJH 不是数：配置错
                int nDigits = 0;                      // 20261031 ZJH 小数位数，缺省 0
                if (n.vecArgs.size() > 1) {           // 20261031 ZJH 给了小数位数
                    Value k;  // 20261031 ZJH 小数位数的值
                    st = scalarArg(n, 1, &k);         // 20261031 ZJH 第二个参数按标量求
                    if (st != EvalStatus::Ok) return st;  // 20261031 ZJH 不是正常值原样上交
                    if (k.kind != ValueKind::Number || k.dNum < 0.0 || k.dNum > 10.0 || std::floor(k.dNum) != k.dNum)  // 20261031 ZJH 小数位数要是 0–10 的整数
                        return failConfig(n, QCoreApplication::translate("Expr", "round 的小数位数要是 0–10 的整数"));
                    nDigits = static_cast<int>(k.dNum);                  // 20261031 ZJH 取小数位数
                }
                const double dScale = std::pow(10.0, nDigits);           // 20261031 ZJH 10 的位数次方
                const double d = std::round(x.dNum * dScale) / dScale;   // std::round：一半远离零
                if (!std::isfinite(d)) return fail(n, QCoreApplication::translate("Expr", "round 的结果不是有限数"));  // 20261031 ZJH 结果非有限：数据问题
                *pOut = Value::number(d);  // 20261031 ZJH 交回结果
                return EvalStatus::Ok;     // 20261031 ZJH 成功
            }
            case Func::Min:                // 20261031 ZJH 最小值
            case Func::Max:                // 20261031 ZJH 最大值
            case Func::Sum:                // 20261031 ZJH 求和
            case Func::Avg: {              // 20261031 ZJH 平均：四个汇总函数共用收数
                std::vector<double> vec;   // 20261031 ZJH 收到的数
                const EvalStatus st = collectNumbers(n, &vec);  // 20261031 ZJH 收全部参数里的数
                if (st != EvalStatus::Ok) return st;            // 20261031 ZJH 出错原样上交
                double d = vec.front();    // 20261031 ZJH 从第一个数起算
                if (n.func == Func::Min) { for (double e : vec) d = std::min(d, e); }  // 20261031 ZJH 最小值
                else if (n.func == Func::Max) { for (double e : vec) d = std::max(d, e); }  // 20261031 ZJH 最大值
                else {                     // 20261031 ZJH 求和或平均
                    d = 0.0;               // 20261031 ZJH 从 0 累加
                    for (double e : vec) d += e;  // 20261031 ZJH 累加
                    if (n.func == Func::Avg) d /= static_cast<double>(vec.size());  // 20261031 ZJH 平均：除以个数
                }
                if (!std::isfinite(d)) return fail(n, QCoreApplication::translate("Expr", "%1 的结果不是有限数").arg(n.strText));  // 20261031 ZJH 结果非有限：数据问题
                *pOut = Value::number(d);  // 20261031 ZJH 交回结果
                return EvalStatus::Ok;     // 20261031 ZJH 成功
            }
            case Func::Count: {            // 20261031 ZJH 计数：列表算个数，单值算 1
                Value v;                   // 20261031 ZJH 参数的值
                const EvalStatus st = eval(n.vecArgs[0], Want::List, &v);  // 20261031 ZJH 参数按列表处求
                if (st != EvalStatus::Ok) return st;                       // 20261031 ZJH 不是正常值原样上交
                *pOut = Value::number(v.kind == ValueKind::List ? static_cast<double>(v.vecList.size()) : 1.0);  // 20261031 ZJH 列表取长度，单值算 1
                return EvalStatus::Ok;  // 20261031 ZJH 成功
            }
            case Func::Contains:        // 20261031 ZJH 包含子串
            case Func::Regex: {         // 20261031 ZJH 正则匹配（与包含共用参数检查）
                Value s;                // 20261031 ZJH 被查的文字
                EvalStatus st = scalarArg(n, 0, &s);  // 20261031 ZJH 第一个参数按标量求
                if (st != EvalStatus::Ok) return st;  // 20261031 ZJH 不是正常值原样上交
                Value p;                // 20261031 ZJH 子串或正则
                st = scalarArg(n, 1, &p);             // 20261031 ZJH 第二个参数按标量求
                if (st != EvalStatus::Ok) return st;  // 20261031 ZJH 不是正常值原样上交
                if (s.kind != ValueKind::Text || p.kind != ValueKind::Text) return failConfig(n, QCoreApplication::translate("Expr", "%1 的两个参数都要是文字").arg(n.strText));  // 20261031 ZJH 两个参数都要是文字
                if (n.func == Func::Contains) { *pOut = Value::boolean(s.strText.contains(p.strText)); return EvalStatus::Ok; }  // 20261031 ZJH 包含：直接查子串
                const QRegularExpression re(p.strText);                   // 20261031 ZJH 编译正则
                if (!re.isValid()) return failConfig(n, QCoreApplication::translate("Expr", "正则写错了：%1").arg(re.errorString()));  // 20261031 ZJH 正则写错：配置错
                *pOut = Value::boolean(re.match(s.strText).hasMatch());   // 部分匹配：要整段匹配自己加 ^ $
                return EvalStatus::Ok;  // 20261031 ZJH 成功
            }
        }
        return failConfig(n, QCoreApplication::translate("Expr", "内部错误：未知函数"));  // 20261031 ZJH 走不到：防御
    }

    const std::vector<Node>&  m_nodes;  // 20261031 ZJH 节点表
    const QVector<Reference>& m_refs;   // 20261031 ZJH 引用表
    const Resolver&           m_fn;     // 20261031 ZJH 取值回调
    Error*                    m_pErr;   // 20261031 ZJH 错误出参，可为空
};
}  // namespace

// 20261031 ZJH 求值整条表达式，只读，可多线程同时调
EvalStatus Program::evaluate(const Resolver& fnResolve, Value* pOut, Error* pErr) const {
    if (m_nRoot < 0) {  // 20261031 ZJH 没编译过的空程序
        if (pErr) { pErr->nLine = 0; pErr->nCol = 0; pErr->strMessage = QCoreApplication::translate("Expr", "表达式没编译"); pErr->bConfig = true; }  // 20261031 ZJH 写原因：没编译，算配置错
        return EvalStatus::Error;  // 20261031 ZJH 求值出错
    }
    Value v;                       // 20261031 ZJH 结果
    Evaluator ev(m_vecNodes, m_vecRefs, fnResolve, pErr);       // 20261031 ZJH 建求值器
    const EvalStatus st = ev.eval(m_nRoot, Want::Scalar, &v);   // 顶层按标量处：一个引用要恰好一个值
    if (st == EvalStatus::Ok && pOut) *pOut = std::move(v);     // 20261031 ZJH 成功且调用方要结果才交出
    return st;  // 20261031 ZJH 交回状态
}

// ============================== 引用抽取与改名跟随 ==============================
QVector<Reference> referencesIn(const QString& strText) {
    // 20260929 ZJH 不走完整词法（语法错也要抽）：只认字符串字面量（跳过）与花括号
    QVector<Reference> vec;
    int n = 0;  // 20261031 ZJH 当前扫描下标
    while (n < strText.size()) {  // 20261031 ZJH 扫完整段原文
        const QChar c = strText.at(n);  // 20261031 ZJH 当前字符
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {  // 20261031 ZJH 引号：跳过整个字符串字面量
            int k = n + 1;              // 20261031 ZJH 找配对引号的扫描下标
            while (k < strText.size() && strText.at(k) != c && strText.at(k) != QLatin1Char('\n')) k += strText.at(k) == QLatin1Char('\\') ? 2 : 1;  // 20261031 ZJH 遇反斜杠跳两个字符，到配对引号或换行为止
            n = k + 1;                  // 20261031 ZJH 跳到字符串后面
            continue;
        }
        if (c == QLatin1Char('{')) {    // 20261031 ZJH 左花括号：可能是引用
            int k = n + 1;              // 20261031 ZJH 找右花括号的扫描下标
            while (k < strText.size() && strText.at(k) != QLatin1Char('}') && strText.at(k) != QLatin1Char('{') && strText.at(k) != QLatin1Char('\n')) ++k;  // 20261031 ZJH 扫到右花括号、又一个左花括号或换行为止
            if (k < strText.size() && strText.at(k) == QLatin1Char('}')) {  // 20261031 ZJH 找到了右花括号
                Reference ref;          // 20261031 ZJH 新引用
                if (splitRef(strText.mid(n + 1, k - n - 1), &ref.strNode, &ref.strField, nullptr)) {  // 20261031 ZJH 拆得开才算引用，拆不开就忽略
                    ref.strKey = ref.strNode + QLatin1Char('.') + ref.strField;                       // 20261031 ZJH 结果表键
                    ref.nStart = n;     // 20261031 ZJH 在原文里的起点
                    ref.nLength = k + 1 - n;  // 20261031 ZJH 长度含两个花括号
                    vec.push_back(ref);       // 20261031 ZJH 收下
                }
                n = k + 1;                    // 20261031 ZJH 跳过这个引用
                continue;
            }
            n = k;   // 没收尾 / 里面又碰到花括号：从那里接着扫
            continue;
        }
        ++n;         // 20261031 ZJH 普通字符
    }
    return vec;      // 20261031 ZJH 交回抽到的全部引用
}

// 20261031 ZJH 改名跟随：把引用里改了名的节点名换成新名，别处原文照抄
QString renameReferences(const QString& strText, const std::function<QString(const QString& strNode)>& fnRename) {
    // 20260929 ZJH 只重写改了名的那几处（按规范写法 {新名.字段}），别处原文照抄
    const QVector<Reference> refs = referencesIn(strText);
    QString out;  // 20261031 ZJH 重写后的文字
    int nLast = 0;  // 20261031 ZJH 上一段原文已抄到的位置
    // 20261031 ZJH 逐个引用看要不要改名
    for (const Reference& ref : refs) {
        const QString strNew = fnRename ? fnRename(ref.strNode) : ref.strNode;  // 20261031 ZJH 问新名，没给回调就不改
        if (strNew == ref.strNode) continue;  // 20261031 ZJH 名字没变：这一处原文照抄
        out += strText.mid(nLast, ref.nStart - nLast);  // 20261031 ZJH 先抄这处引用之前的原文
        out += QLatin1Char('{') + strNew + QLatin1Char('.') + ref.strField + QLatin1Char('}');  // 20261031 ZJH 按规范写法写新的引用
        nLast = ref.nStart + ref.nLength;               // 20261031 ZJH 下次从这处引用后面接着抄
    }
    out += strText.mid(nLast);  // 20261031 ZJH 抄最后一段原文
    return out;                 // 20261031 ZJH 交回重写后的文字
}

}
