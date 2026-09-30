#include "Expr.h"
#include <QMetaType>
#include <QRegularExpression>
#include <algorithm>   // std::min / std::max
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::expr {

// ============================== 值 / 错误 ==============================
Value Value::number(double d) { Value v; v.kind = ValueKind::Number; v.dNum = d; return v; }
Value Value::boolean(bool b) { Value v; v.kind = ValueKind::Bool; v.bVal = b; return v; }
Value Value::text(const QString& s) { Value v; v.kind = ValueKind::Text; v.strText = s; return v; }
Value Value::list(std::vector<Value> vec) { Value v; v.kind = ValueKind::List; v.vecList = std::move(vec); return v; }

QString Error::toString() const {
    // 20260929 ZJH 有位置就带上「第 L 行第 C 列：」，给现场一眼对到表达式哪一处
    if (nLine <= 0) return strMessage;
    return QCoreApplication::translate("Expr", "第 %1 行第 %2 列：%3").arg(nLine).arg(nCol).arg(strMessage);
}

bool valueFromVariant(const QVariant& v, Value* pOut, QString* pErr) {
    // 20260929 ZJH 结果表里各算子写的是 QVariant：数值型一律当数，bool 当真假，QString 当文字；别的（图、字典、嵌套列表……）不收
    switch (v.typeId()) {
        case QMetaType::Bool:
            if (pOut) *pOut = Value::boolean(v.toBool());
            return true;
        case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
        case QMetaType::Double: case QMetaType::Float: case QMetaType::Short: case QMetaType::UShort:
        case QMetaType::Long: case QMetaType::ULong: case QMetaType::Char: case QMetaType::SChar: case QMetaType::UChar:
            if (pOut) *pOut = Value::number(v.toDouble());
            return true;
        case QMetaType::QString:
            if (pOut) *pOut = Value::text(v.toString());
            return true;
        default:
            break;
    }
    if (pErr) *pErr = v.isValid() ? QCoreApplication::translate("Expr", "不是数、真假或文字（%1）").arg(QString::fromLatin1(v.typeName()))
                                  : QCoreApplication::translate("Expr", "不是数、真假或文字（空值）");
    return false;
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

struct Node {
    Op               op = Op::Num;
    int              nLine = 1;       // 位置：运算符 / 引用的左花括号 / 函数名 / 下标的左方括号 / 字面量起点
    int              nCol = 1;
    double           dNum = 0.0;      // Num
    bool             bVal = false;    // Bool
    QString          strText;         // Text；Call 时是函数名（报错用）
    int              a = -1;          // 子节点下标：一元的操作数、二元的左边、下标的被取者
    int              b = -1;          // 二元的右边、下标的下标
    int              nRef = -1;       // Ref：引用表下标
    Func             func = Func::Abs;
    std::vector<int> vecArgs;         // Call：参数节点下标
};

Program::Program() = default;
Program::~Program() = default;

// ============================== 词法 ==============================
namespace {
enum class Tok { End, Num, Str, Ref, Ident, LParen, RParen, LBracket, RBracket, Comma,
                 Plus, Minus, Star, Slash, Percent, Caret, Bang, Lt, Le, Gt, Ge, EqEq, Ne, AndAnd, OrOr };

struct Token {
    Tok     tok = Tok::End;
    int     nPos = 0;       // 在原文里的下标
    int     nLen = 0;       // 长度
    int     nLine = 1;      // 行（1 起）
    int     nCol = 1;       // 列（1 起）
    double  dNum = 0.0;     // Num 的值
    QString strText;        // Str：转义后的值；Ident：名字
    QString strNode;        // Ref：节点名（已去首尾空白）
    QString strField;       // Ref：字段名
};

bool isAsciiLetter(QChar c) { return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z')); }
bool isAsciiDigit(QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); }

// 20260929 ZJH 花括号里的原文 → 节点 / 字段（去首尾空白后切在最后一个点）；不合规返回假并说明
bool splitRef(const QString& strInner, QString* pNode, QString* pField, QString* pErr) {
    const QString s = strInner.trimmed();
    if (s.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用是空的：要写成 {节点.字段}"); return false; }
    const qsizetype nDot = s.lastIndexOf(QLatin1Char('.'));   // 20260930 ZJH 合 main：与 QString 下标同型
    if (nDot < 0) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用要写成 {节点.字段}：「%1」里没有点").arg(s); return false; }
    const QString strNode = s.left(nDot).trimmed();
    const QString strField = s.mid(nDot + 1).trimmed();
    if (strNode.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用缺节点名：「%1」").arg(s); return false; }
    if (strField.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Expr", "引用缺字段名：「%1」").arg(s); return false; }
    *pNode = strNode;
    *pField = strField;
    return true;
}

// 20260929 ZJH 词法器：一次扫完，出错立刻停并给出位置
class Lexer {
public:
    explicit Lexer(const QString& s) : m_s(s) {}

    bool run(std::vector<Token>* pOut, Error* pErr) {
        while (true) {
            skipSpace();
            Token t;
            t.nPos = m_nPos;
            t.nLine = m_nLine;
            t.nCol = m_nPos - m_nLineStart + 1;
            if (m_nPos >= m_s.size()) { t.tok = Tok::End; pOut->push_back(t); return true; }
            const QChar c = m_s.at(m_nPos);
            if (isAsciiDigit(c) || (c == QLatin1Char('.') && isAsciiDigit(peek(1)))) {
                if (!lexNumber(&t, pErr)) return false;
            } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                if (!lexString(&t, pErr)) return false;
            } else if (c == QLatin1Char('{')) {
                if (!lexRef(&t, pErr)) return false;
            } else if (isAsciiLetter(c) || c == QLatin1Char('_')) {
                int n = m_nPos;
                while (n < m_s.size() && (isAsciiLetter(m_s.at(n)) || isAsciiDigit(m_s.at(n)) || m_s.at(n) == QLatin1Char('_'))) ++n;
                t.tok = Tok::Ident;
                t.strText = m_s.mid(m_nPos, n - m_nPos);
                t.nLen = n - m_nPos;
                m_nPos = n;
            } else if (!lexOperator(&t, pErr)) {
                return false;
            }
            pOut->push_back(t);
        }
    }

private:
    QChar peek(int nAhead) const { const int n = m_nPos + nAhead; return n < m_s.size() ? m_s.at(n) : QChar(); }
    void skipSpace() {
        while (m_nPos < m_s.size()) {
            const QChar c = m_s.at(m_nPos);
            if (c == QLatin1Char('\n')) { ++m_nPos; ++m_nLine; m_nLineStart = m_nPos; continue; }
            if (c == QLatin1Char(' ') || c == QLatin1Char('\t') || c == QLatin1Char('\r')) { ++m_nPos; continue; }
            break;
        }
    }
    static void fail(Error* pErr, const Token& t, const QString& strMsg) {
        if (!pErr) return;
        pErr->nLine = t.nLine;
        pErr->nCol = t.nCol;
        pErr->strMessage = strMsg;
        pErr->bConfig = true;   // 语法错：要改表达式
    }
    // 20260929 ZJH 数：[0-9]* ('.' [0-9]*)? ([eE] [+-]? [0-9]+)?；有 e 却没指数数字算写错
    bool lexNumber(Token* pT, Error* pErr) {
        int n = m_nPos;
        while (n < m_s.size() && isAsciiDigit(m_s.at(n))) ++n;
        if (n < m_s.size() && m_s.at(n) == QLatin1Char('.')) {
            ++n;
            while (n < m_s.size() && isAsciiDigit(m_s.at(n))) ++n;
        }
        if (n < m_s.size() && (m_s.at(n) == QLatin1Char('e') || m_s.at(n) == QLatin1Char('E'))) {
            int k = n + 1;
            if (k < m_s.size() && (m_s.at(k) == QLatin1Char('+') || m_s.at(k) == QLatin1Char('-'))) ++k;
            const int nDigits = k;
            while (k < m_s.size() && isAsciiDigit(m_s.at(k))) ++k;
            if (k == nDigits) { fail(pErr, *pT, QCoreApplication::translate("Expr", "数写错了：「%1」（指数后面要有数字）").arg(m_s.mid(m_nPos, k - m_nPos))); return false; }
            n = k;
        }
        bool bOk = false;
        const double d = QStringView(m_s).mid(m_nPos, n - m_nPos).toDouble(&bOk);   // C 口径（不看区域设置）
        if (!bOk) { fail(pErr, *pT, QCoreApplication::translate("Expr", "数写错了：「%1」").arg(m_s.mid(m_nPos, n - m_nPos))); return false; }
        pT->tok = Tok::Num;
        pT->dNum = d;
        pT->nLen = n - m_nPos;
        m_nPos = n;
        return true;
    }
    // 20260929 ZJH 文字：两种引号；转义 \\ \" \' \n \t，别的「\x」原样留着（正则里的 \d 不用写两遍）；不许跨行
    bool lexString(Token* pT, Error* pErr) {
        const QChar q = m_s.at(m_nPos);
        QString strVal;
        int n = m_nPos + 1;
        while (true) {
            if (n >= m_s.size() || m_s.at(n) == QLatin1Char('\n')) {
                fail(pErr, *pT, QCoreApplication::translate("Expr", "文字没收尾：从这里开始的 %1 没有配对的另一半（文字不能跨行）").arg(q));
                return false;
            }
            const QChar c = m_s.at(n);
            if (c == q) { ++n; break; }
            if (c == QLatin1Char('\\') && n + 1 < m_s.size()) {
                const QChar e = m_s.at(n + 1);
                if (e == QLatin1Char('n')) strVal += QLatin1Char('\n');
                else if (e == QLatin1Char('t')) strVal += QLatin1Char('\t');
                else if (e == QLatin1Char('\\') || e == QLatin1Char('"') || e == QLatin1Char('\'')) strVal += e;
                else { strVal += QLatin1Char('\\'); strVal += e; }
                n += 2;
                continue;
            }
            strVal += c;
            ++n;
        }
        pT->tok = Tok::Str;
        pT->strText = strVal;
        pT->nLen = n - m_nPos;
        m_nPos = n;
        return true;
    }
    // 20260929 ZJH 引用：{ … }，里面不许换行、不许再有花括号
    bool lexRef(Token* pT, Error* pErr) {
        int n = m_nPos + 1;
        while (n < m_s.size() && m_s.at(n) != QLatin1Char('}')) {
            if (m_s.at(n) == QLatin1Char('\n')) break;
            if (m_s.at(n) == QLatin1Char('{')) { fail(pErr, *pT, QCoreApplication::translate("Expr", "引用里不能再有花括号")); return false; }
            ++n;
        }
        if (n >= m_s.size() || m_s.at(n) != QLatin1Char('}')) { fail(pErr, *pT, QCoreApplication::translate("Expr", "引用缺右花括号：要写成 {节点.字段}")); return false; }
        QString strErr;
        if (!splitRef(m_s.mid(m_nPos + 1, n - m_nPos - 1), &pT->strNode, &pT->strField, &strErr)) { fail(pErr, *pT, strErr); return false; }
        pT->tok = Tok::Ref;
        pT->nLen = n + 1 - m_nPos;
        m_nPos = n + 1;
        return true;
    }
    bool lexOperator(Token* pT, Error* pErr) {
        const QChar c = m_s.at(m_nPos);
        const QChar c2 = peek(1);
        auto one = [&](Tok tok) { pT->tok = tok; pT->nLen = 1; m_nPos += 1; return true; };
        auto two = [&](Tok tok) { pT->tok = tok; pT->nLen = 2; m_nPos += 2; return true; };
        switch (c.unicode()) {
            case '(': return one(Tok::LParen);
            case ')': return one(Tok::RParen);
            case '[': return one(Tok::LBracket);
            case ']': return one(Tok::RBracket);
            case ',': return one(Tok::Comma);
            case '+': return one(Tok::Plus);
            case '-': return one(Tok::Minus);
            case '*': return one(Tok::Star);
            case '/': return one(Tok::Slash);
            case '%': return one(Tok::Percent);
            case '^': return one(Tok::Caret);
            case '<': return c2 == QLatin1Char('=') ? two(Tok::Le) : one(Tok::Lt);
            case '>': return c2 == QLatin1Char('=') ? two(Tok::Ge) : one(Tok::Gt);
            case '!': return c2 == QLatin1Char('=') ? two(Tok::Ne) : one(Tok::Bang);
            case '=':
                if (c2 == QLatin1Char('=')) return two(Tok::EqEq);
                fail(pErr, *pT, QCoreApplication::translate("Expr", "比较相等要写 ==（一个 = 不是比较）"));
                return false;
            case '&':
                if (c2 == QLatin1Char('&')) return two(Tok::AndAnd);
                fail(pErr, *pT, QCoreApplication::translate("Expr", "「并且」要写 &&"));
                return false;
            case '|':
                if (c2 == QLatin1Char('|')) return two(Tok::OrOr);
                fail(pErr, *pT, QCoreApplication::translate("Expr", "「或者」要写 ||"));
                return false;
            default:
                break;
        }
        fail(pErr, *pT, QCoreApplication::translate("Expr", "认不得的字符「%1」（引用要写成 {节点.字段}，文字要加引号）").arg(c));
        return false;
    }

    const QString& m_s;
    int m_nPos = 0;         // 当前下标
    int m_nLine = 1;        // 当前行
    int m_nLineStart = 0;   // 当前行首的下标（算列用）
};

// 20260929 ZJH 函数表：名字 → 编号与参数个数（nMax < 0 = 不限）
struct FuncSpec { const char* szName; Func func; int nMin; int nMax; };
const FuncSpec kFuncs[] = {
    {"abs", Func::Abs, 1, 1}, {"sqrt", Func::Sqrt, 1, 1}, {"round", Func::Round, 1, 2},
    {"min", Func::Min, 1, -1}, {"max", Func::Max, 1, -1}, {"sum", Func::Sum, 1, -1}, {"avg", Func::Avg, 1, -1},
    {"count", Func::Count, 1, 1}, {"contains", Func::Contains, 2, 2}, {"regex", Func::Regex, 2, 2},
};
const FuncSpec* findFunc(const QString& strName) {
    for (const FuncSpec& f : kFuncs) if (strName == QLatin1String(f.szName)) return &f;
    return nullptr;
}
}  // namespace

// ============================== 语法 ==============================
// 20260929 ZJH 递归下降（优先级由低到高）：|| → && → == != → < <= > >= → + - → * / % → 一元 - ! → ^（右结合）→ 后缀 [k] → 原子
class Parser {
public:
    Parser(const QString& strText, const std::vector<Token>& toks, Program* pProg) : m_strText(strText), m_toks(toks), m_pProg(pProg) {}

    bool parse(Error* pErr) {
        if (cur().tok == Tok::End) {   // 空的 / 只有空白：指到开头（结束符的位置在空白之后，指那里反而让人找不着）
            Token t0;
            fail(t0, QCoreApplication::translate("Expr", "表达式是空的"));
            *pErr = m_err;
            return false;
        }
        const int nRoot = parseOr();
        if (nRoot < 0) { *pErr = m_err; return false; }
        if (cur().tok != Tok::End) {
            fail(cur(), QCoreApplication::translate("Expr", "多出来的「%1」（前面已经是一个完整的表达式；两段之间少了运算符？）").arg(m_strText.mid(cur().nPos, cur().nLen)));
            *pErr = m_err;
            return false;
        }
        m_pProg->m_nRoot = nRoot;
        m_pProg->m_strText = m_strText;
        markListContexts();   // 20260929 ZJH P5c
        return true;
    }

private:
    const Token& cur() const { return m_toks[static_cast<size_t>(m_nTok)]; }
    void advance() { if (cur().tok != Tok::End) ++m_nTok; }
    int fail(const Token& t, const QString& strMsg) {
        if (m_err.strMessage.isEmpty()) { m_err.nLine = t.nLine; m_err.nCol = t.nCol; m_err.strMessage = strMsg; m_err.bConfig = true; }   // 语法错：要改表达式
        return -1;
    }
    int addNode(Node n) {
        m_pProg->m_vecNodes.push_back(std::move(n));
        return static_cast<int>(m_pProg->m_vecNodes.size()) - 1;
    }
    int binary(Op op, const Token& t, int a, int b) {
        Node n;
        n.op = op;
        n.nLine = t.nLine;
        n.nCol = t.nCol;
        n.a = a;
        n.b = b;
        return addNode(std::move(n));
    }
    // 20260929 ZJH 左结合的一层：next() 解析更紧的一层，ops 里的运算符把它们串起来
    template <typename NextFn>
    int leftAssoc(NextFn next, std::initializer_list<std::pair<Tok, Op>> ops) {
        int a = next();
        if (a < 0) return -1;
        while (true) {
            Op op = Op::Num;
            bool bHit = false;
            for (const auto& [tok, o] : ops) if (cur().tok == tok) { op = o; bHit = true; break; }
            if (!bHit) return a;
            const Token t = cur();
            advance();
            const int b = next();
            if (b < 0) return -1;
            a = binary(op, t, a, b);
        }
    }
    // 20260929 ZJH P5c：标出「列表处」的引用——汇总函数（min max sum avg count）的直接参数、下标的被取者，与求值时按列表取回的口径一致；
    // 括号不产生节点，所以 count(({A.x})) 也算直接参数；sum({A.x} + 1) 里的引用在加法里，是标量处
    void markListContexts() {
        const auto fnMark = [this](int idx) {
            const Node& n = m_pProg->m_vecNodes[static_cast<size_t>(idx)];
            if (n.op == Op::Ref) m_pProg->m_vecRefs[n.nRef].bListOk = true;
        };
        for (const Node& n : m_pProg->m_vecNodes) {
            if (n.op == Op::Index) {
                fnMark(n.a);
            } else if (n.op == Op::Call && (n.func == Func::Min || n.func == Func::Max || n.func == Func::Sum || n.func == Func::Avg || n.func == Func::Count)) {
                for (int nArg : n.vecArgs) fnMark(nArg);
            }
        }
    }
    int parseOr() { return leftAssoc([this] { return parseAnd(); }, {{Tok::OrOr, Op::Or}}); }
    int parseAnd() { return leftAssoc([this] { return parseEquality(); }, {{Tok::AndAnd, Op::And}}); }
    int parseEquality() { return leftAssoc([this] { return parseRelational(); }, {{Tok::EqEq, Op::Eq}, {Tok::Ne, Op::Ne}}); }
    int parseRelational() {
        return leftAssoc([this] { return parseAdditive(); }, {{Tok::Lt, Op::Lt}, {Tok::Le, Op::Le}, {Tok::Gt, Op::Gt}, {Tok::Ge, Op::Ge}});
    }
    int parseAdditive() { return leftAssoc([this] { return parseTerm(); }, {{Tok::Plus, Op::Add}, {Tok::Minus, Op::Sub}}); }
    int parseTerm() { return leftAssoc([this] { return parseUnary(); }, {{Tok::Star, Op::Mul}, {Tok::Slash, Op::Div}, {Tok::Percent, Op::Mod}}); }
    // 20260929 ZJH 一元比乘方松：-2^2 = -(2^2)；乘方的右边可以带负号：2^-1
    int parseUnary() {
        if (cur().tok == Tok::Minus || cur().tok == Tok::Bang) {
            const Token t = cur();
            advance();
            const int a = parseUnary();
            if (a < 0) return -1;
            return binary(t.tok == Tok::Minus ? Op::Neg : Op::Not, t, a, -1);
        }
        return parsePower();
    }
    // 20260929 ZJH 乘方右结合：2^3^2 = 2^(3^2)
    int parsePower() {
        const int a = parsePostfix();
        if (a < 0) return -1;
        if (cur().tok != Tok::Caret) return a;
        const Token t = cur();
        advance();
        const int b = parseUnary();
        if (b < 0) return -1;
        return binary(Op::Pow, t, a, b);
    }
    int parsePostfix() {
        int a = parsePrimary();
        if (a < 0) return -1;
        while (cur().tok == Tok::LBracket) {
            const Token t = cur();
            advance();
            const int b = parseOr();
            if (b < 0) return -1;
            if (cur().tok != Tok::RBracket) return fail(cur(), QCoreApplication::translate("Expr", "下标缺右方括号 ]"));
            advance();
            a = binary(Op::Index, t, a, b);
        }
        return a;
    }
    int parsePrimary() {
        const Token t = cur();
        Node n;
        n.nLine = t.nLine;
        n.nCol = t.nCol;
        switch (t.tok) {
            case Tok::Num:
                advance();
                n.op = Op::Num;
                n.dNum = t.dNum;
                return addNode(std::move(n));
            case Tok::Str:
                advance();
                n.op = Op::Text;
                n.strText = t.strText;
                return addNode(std::move(n));
            case Tok::Ref: {
                advance();
                Reference ref;
                ref.strNode = t.strNode;
                ref.strField = t.strField;
                ref.strKey = t.strNode + QLatin1Char('.') + t.strField;
                ref.nStart = t.nPos;
                ref.nLength = t.nLen;
                m_pProg->m_vecRefs.push_back(ref);
                n.op = Op::Ref;
                n.nRef = static_cast<int>(m_pProg->m_vecRefs.size()) - 1;
                return addNode(std::move(n));
            }
            case Tok::LParen: {
                advance();
                const int a = parseOr();
                if (a < 0) return -1;
                if (cur().tok != Tok::RParen) return fail(cur(), QCoreApplication::translate("Expr", "缺右括号 )"));
                advance();
                return a;
            }
            case Tok::Ident: {
                if (t.strText == QLatin1String("true") || t.strText == QLatin1String("false")) {
                    advance();
                    n.op = Op::Bool;
                    n.bVal = t.strText == QLatin1String("true");
                    return addNode(std::move(n));
                }
                advance();
                if (cur().tok != Tok::LParen)
                    return fail(t, QCoreApplication::translate("Expr", "认不得「%1」：引用要写成 {节点.字段}，函数要带括号，文字要加引号").arg(t.strText));
                const FuncSpec* pSpec = findFunc(t.strText);
                if (!pSpec) return fail(t, QCoreApplication::translate("Expr", "没有函数 %1（能用的：abs sqrt round min max sum avg count contains regex）").arg(t.strText));
                advance();   // 左括号
                std::vector<int> vecArgs;
                if (cur().tok != Tok::RParen) {
                    while (true) {
                        const int a = parseOr();
                        if (a < 0) return -1;
                        vecArgs.push_back(a);
                        if (cur().tok == Tok::Comma) { advance(); continue; }
                        break;
                    }
                }
                if (cur().tok != Tok::RParen) return fail(cur(), QCoreApplication::translate("Expr", "%1( 缺右括号 )").arg(t.strText));
                advance();
                const int nArgs = static_cast<int>(vecArgs.size());
                if (nArgs < pSpec->nMin || (pSpec->nMax >= 0 && nArgs > pSpec->nMax)) {
                    QString strNeed;
                    if (pSpec->nMax < 0) return fail(t, QCoreApplication::translate("Expr", "%1 至少要 %2 个参数").arg(t.strText).arg(pSpec->nMin));
                    strNeed = pSpec->nMin == pSpec->nMax ? QString::number(pSpec->nMin) : QCoreApplication::translate("Expr", "%1 或 %2").arg(pSpec->nMin).arg(pSpec->nMax);
                    return fail(t, QCoreApplication::translate("Expr", "%1 要 %2 个参数，给了 %3 个").arg(t.strText, strNeed).arg(nArgs));
                }
                n.op = Op::Call;
                n.func = pSpec->func;
                n.strText = t.strText;
                n.vecArgs = std::move(vecArgs);
                return addNode(std::move(n));
            }
            default:
                break;
        }
        return fail(t, QCoreApplication::translate("Expr", "这里缺一个值（数、文字、引用、函数或括号）"));
    }

    const QString&            m_strText;
    const std::vector<Token>& m_toks;
    Program*                  m_pProg;
    int                       m_nTok = 0;
    Error                     m_err;
};

ProgramPtr compile(const QString& strText, Error* pErr) {
    Error err;
    std::vector<Token> toks;
    if (!Lexer(strText).run(&toks, &err)) { if (pErr) *pErr = err; return nullptr; }
    auto pProg = std::make_shared<Program>();
    Parser parser(strText, toks, pProg.get());   // 原文由 Parser（友元）写进程序
    if (!parser.parse(&err)) { if (pErr) *pErr = err; return nullptr; }
    return pProg;
}

// ============================== 求值 ==============================
namespace {
// 20260929 ZJH 求值时引用要的形态：标量处（一个值）或列表处（汇总函数的参数、下标的被取者）
enum class Want { Scalar, List };

class Evaluator {
public:
    Evaluator(const std::vector<Node>& nodes, const QVector<Reference>& refs, const Resolver& fn, Error* pErr)
        : m_nodes(nodes), m_refs(refs), m_fn(fn), m_pErr(pErr) {}

    EvalStatus eval(int idx, Want want, Value* pOut) {
        const Node& n = m_nodes[static_cast<size_t>(idx)];
        switch (n.op) {
            case Op::Num: *pOut = Value::number(n.dNum); return EvalStatus::Ok;
            case Op::Bool: *pOut = Value::boolean(n.bVal); return EvalStatus::Ok;
            case Op::Text: *pOut = Value::text(n.strText); return EvalStatus::Ok;
            case Op::Ref: return evalRef(n, want, pOut);
            case Op::Neg: {
                Value v;
                const EvalStatus st = eval(n.a, Want::Scalar, &v);
                if (st != EvalStatus::Ok) return st;
                if (v.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "负号要数"));
                *pOut = Value::number(-v.dNum);
                return EvalStatus::Ok;
            }
            case Op::Not: {
                Value v;
                const EvalStatus st = eval(n.a, Want::Scalar, &v);
                if (st != EvalStatus::Ok) return st;
                if (v.kind != ValueKind::Bool) return failConfig(n, QCoreApplication::translate("Expr", "「!」要真假"));
                *pOut = Value::boolean(!v.bVal);
                return EvalStatus::Ok;
            }
            case Op::And:
            case Op::Or: return evalLogic(n, pOut);
            case Op::Index: return evalIndex(n, pOut);
            case Op::Call: return evalCall(n, pOut);
            default: return evalBinary(n, pOut);
        }
    }

private:
    // 20260929 ZJH fail = 数据问题（这一件的数据：除以 0、缺值、越界……）；failConfig = 配置错（要改规则：类型不对、多值进标量……）
    EvalStatus fail(const Node& n, const QString& strMsg, bool bConfig = false) {
        if (m_pErr) { m_pErr->nLine = n.nLine; m_pErr->nCol = n.nCol; m_pErr->strMessage = strMsg; m_pErr->bConfig = bConfig; }
        return EvalStatus::Error;
    }
    EvalStatus failConfig(const Node& n, const QString& strMsg) { return fail(n, strMsg, true); }
    static QString opText(Op op) {
        switch (op) {
            case Op::Add: return QStringLiteral("+");
            case Op::Sub: return QStringLiteral("-");
            case Op::Mul: return QStringLiteral("*");
            case Op::Div: return QStringLiteral("/");
            case Op::Mod: return QStringLiteral("%");
            case Op::Pow: return QStringLiteral("^");
            case Op::Lt: return QStringLiteral("<");
            case Op::Le: return QStringLiteral("<=");
            case Op::Gt: return QStringLiteral(">");
            case Op::Ge: return QStringLiteral(">=");
            case Op::Eq: return QStringLiteral("==");
            case Op::Ne: return QStringLiteral("!=");
            case Op::And: return QStringLiteral("&&");
            case Op::Or: return QStringLiteral("||");
            default: return QString();
        }
    }
    // 20260929 ZJH 取引用的那一串值：不适用 → Skipped；结果表里没有 → 报错（指到左花括号）
    EvalStatus lookup(const Node& n, QVariantList* pVals) {
        const Reference& ref = m_refs[n.nRef];
        QString strWhy;
        const Lookup lk = m_fn ? m_fn(ref, pVals, &strWhy) : Lookup::Missing;
        if (lk == Lookup::Skipped) return EvalStatus::Skipped;
        if (lk == Lookup::Missing) {
            return fail(n, strWhy.isEmpty() ? QCoreApplication::translate("Expr", "结果表里没有 %1（节点还没跑、分支外，或没有这个字段）").arg(ref.strKey) : strWhy);
        }
        return EvalStatus::Ok;
    }
    // 20260929 ZJH 引用：先按列表取回；标量处要恰好一个值（空 = 缺值，多个 = 要下标或汇总）
    EvalStatus evalRef(const Node& n, Want want, Value* pOut) {
        const Reference& ref = m_refs[n.nRef];
        QVariantList vals;
        const EvalStatus stLookup = lookup(n, &vals);
        if (stLookup != EvalStatus::Ok) return stLookup;
        if (want == Want::Scalar) {
            if (vals.isEmpty()) return fail(n, QCoreApplication::translate("Expr", "{%1} 缺值（结果表里这一项是空的）").arg(ref.strKey));
            if (vals.size() > 1) {
                return failConfig(n, QCoreApplication::translate("Expr", "{%1} 有 %2 个值：用 [k] 取第几个，或 min / max / sum / avg / count 汇总").arg(ref.strKey).arg(vals.size()));
            }
            QString strErr;
            if (!valueFromVariant(vals.first(), pOut, &strErr)) return failConfig(n, QCoreApplication::translate("Expr", "{%1} 的值%2").arg(ref.strKey, strErr));
            return EvalStatus::Ok;
        }
        std::vector<Value> vec;
        vec.reserve(static_cast<size_t>(vals.size()));
        for (const QVariant& v : vals) {
            Value e;
            QString strErr;
            if (!valueFromVariant(v, &e, &strErr)) return failConfig(n, QCoreApplication::translate("Expr", "{%1} 的值%2").arg(ref.strKey, strErr));
            vec.push_back(std::move(e));
        }
        *pOut = Value::list(std::move(vec));
        return EvalStatus::Ok;
    }
    // 20260929 ZJH && || 短路：左边定了结果就不求右边（右边里的错误与「不适用」都不算）
    EvalStatus evalLogic(const Node& n, Value* pOut) {
        Value a;
        EvalStatus st = eval(n.a, Want::Scalar, &a);
        if (st != EvalStatus::Ok) return st;
        if (a.kind != ValueKind::Bool) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是真假").arg(opText(n.op)));
        if (n.op == Op::And && !a.bVal) { *pOut = Value::boolean(false); return EvalStatus::Ok; }
        if (n.op == Op::Or && a.bVal) { *pOut = Value::boolean(true); return EvalStatus::Ok; }
        Value b;
        st = eval(n.b, Want::Scalar, &b);
        if (st != EvalStatus::Ok) return st;
        if (b.kind != ValueKind::Bool) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是真假").arg(opText(n.op)));
        *pOut = Value::boolean(b.bVal);
        return EvalStatus::Ok;
    }
    // 20260929 ZJH 下标：只有引用的值（列表）能取；下标是 1 起的整数、不许越界
    EvalStatus evalIndex(const Node& n, Value* pOut) {
        Value a;
        EvalStatus st = eval(n.a, Want::List, &a);
        if (st != EvalStatus::Ok) return st;
        if (a.kind != ValueKind::List) return failConfig(n, QCoreApplication::translate("Expr", "只有引用的值能用下标 [k]"));
        Value k;
        st = eval(n.b, Want::Scalar, &k);
        if (st != EvalStatus::Ok) return st;
        if (k.kind != ValueKind::Number || !std::isfinite(k.dNum) || k.dNum < 1.0 || std::floor(k.dNum) != k.dNum)
            return failConfig(n, QCoreApplication::translate("Expr", "下标要是 1 起的整数"));
        const double dCount = static_cast<double>(a.vecList.size());
        if (k.dNum > dCount) return fail(n, QCoreApplication::translate("Expr", "下标 %1 超出（只有 %2 个值）").arg(k.dNum).arg(a.vecList.size()));
        *pOut = std::move(a.vecList[static_cast<size_t>(k.dNum) - 1]);
        return EvalStatus::Ok;
    }
    EvalStatus evalBinary(const Node& n, Value* pOut) {
        Value a;
        EvalStatus st = eval(n.a, Want::Scalar, &a);
        if (st != EvalStatus::Ok) return st;
        Value b;
        st = eval(n.b, Want::Scalar, &b);
        if (st != EvalStatus::Ok) return st;
        if (n.op == Op::Eq || n.op == Op::Ne) {
            if (a.kind != b.kind) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是同一种（数 / 真假 / 文字）").arg(opText(n.op)));
            bool bEq = false;
            if (a.kind == ValueKind::Number) bEq = a.dNum == b.dNum;
            else if (a.kind == ValueKind::Bool) bEq = a.bVal == b.bVal;
            else bEq = a.strText == b.strText;
            *pOut = Value::boolean(n.op == Op::Eq ? bEq : !bEq);
            return EvalStatus::Ok;
        }
        if (a.kind != ValueKind::Number || b.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "「%1」两边要是数").arg(opText(n.op)));
        double d = 0.0;
        switch (n.op) {
            case Op::Lt: *pOut = Value::boolean(a.dNum < b.dNum); return EvalStatus::Ok;
            case Op::Le: *pOut = Value::boolean(a.dNum <= b.dNum); return EvalStatus::Ok;
            case Op::Gt: *pOut = Value::boolean(a.dNum > b.dNum); return EvalStatus::Ok;
            case Op::Ge: *pOut = Value::boolean(a.dNum >= b.dNum); return EvalStatus::Ok;
            case Op::Add: d = a.dNum + b.dNum; break;
            case Op::Sub: d = a.dNum - b.dNum; break;
            case Op::Mul: d = a.dNum * b.dNum; break;
            case Op::Div:
                if (b.dNum == 0.0) return fail(n, QCoreApplication::translate("Expr", "除数为 0"));
                d = a.dNum / b.dNum;
                break;
            case Op::Mod:
                if (b.dNum == 0.0) return fail(n, QCoreApplication::translate("Expr", "除数为 0（取余）"));
                d = std::fmod(a.dNum, b.dNum);
                break;
            case Op::Pow: d = std::pow(a.dNum, b.dNum); break;
            default: return failConfig(n, QCoreApplication::translate("Expr", "内部错误：未知运算"));
        }
        if (!std::isfinite(d)) return fail(n, QCoreApplication::translate("Expr", "「%1」的结果不是有限数").arg(opText(n.op)));
        *pOut = Value::number(d);
        return EvalStatus::Ok;
    }
    // 20260929 ZJH 汇总函数的参数直接是引用（最常见：max({斑点.面积})）：不经列表值，逐个转成数追加——省一串 Value 的分配（1000 次求值的验收要它）。
    // 报错口径与走 evalRef 那条路一致：转不了的值指到引用，转得了但不是数指到函数
    EvalStatus appendRefNumbers(const Node& nFunc, const Node& nRef, std::vector<double>* pOut) {
        QVariantList vals;
        const EvalStatus st = lookup(nRef, &vals);
        if (st != EvalStatus::Ok) return st;
        for (const QVariant& v : vals) {
            Value e;
            QString strErr;
            if (!valueFromVariant(v, &e, &strErr)) return failConfig(nRef, QCoreApplication::translate("Expr", "{%1} 的值%2").arg(m_refs[nRef.nRef].strKey, strErr));
            if (e.kind != ValueKind::Number) return failConfig(nFunc, QCoreApplication::translate("Expr", "%1 只收数").arg(nFunc.strText));
            pOut->push_back(e.dNum);
        }
        return EvalStatus::Ok;
    }
    // 20260929 ZJH 汇总函数的参数：数或列表（展开），元素都要是数
    EvalStatus collectNumbers(const Node& n, std::vector<double>* pOut) {
        for (int nArg : n.vecArgs) {
            const Node& nArgNode = m_nodes[static_cast<size_t>(nArg)];
            if (nArgNode.op == Op::Ref) {
                const EvalStatus st = appendRefNumbers(n, nArgNode, pOut);
                if (st != EvalStatus::Ok) return st;
                continue;
            }
            Value v;
            const EvalStatus st = eval(nArg, Want::List, &v);
            if (st != EvalStatus::Ok) return st;
            if (v.kind == ValueKind::List) {
                for (const Value& e : v.vecList) {
                    if (e.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "%1 只收数").arg(n.strText));
                    pOut->push_back(e.dNum);
                }
            } else if (v.kind == ValueKind::Number) {
                pOut->push_back(v.dNum);
            } else {
                return failConfig(n, QCoreApplication::translate("Expr", "%1 只收数").arg(n.strText));
            }
        }
        if (pOut->empty()) return fail(n, QCoreApplication::translate("Expr", "%1 没有值可算（列表是空的）").arg(n.strText));
        return EvalStatus::Ok;
    }
    EvalStatus scalarArg(const Node& n, size_t i, Value* pOut) { return eval(n.vecArgs[i], Want::Scalar, pOut); }
    EvalStatus evalCall(const Node& n, Value* pOut) {
        switch (n.func) {
            case Func::Abs:
            case Func::Sqrt: {
                Value x;
                const EvalStatus st = scalarArg(n, 0, &x);
                if (st != EvalStatus::Ok) return st;
                if (x.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "%1 要数").arg(n.strText));
                if (n.func == Func::Abs) { *pOut = Value::number(std::fabs(x.dNum)); return EvalStatus::Ok; }
                if (x.dNum < 0.0) return fail(n, QCoreApplication::translate("Expr", "sqrt 不收负数（%1）").arg(x.dNum));
                *pOut = Value::number(std::sqrt(x.dNum));
                return EvalStatus::Ok;
            }
            case Func::Round: {
                Value x;
                EvalStatus st = scalarArg(n, 0, &x);
                if (st != EvalStatus::Ok) return st;
                if (x.kind != ValueKind::Number) return failConfig(n, QCoreApplication::translate("Expr", "round 要数"));
                int nDigits = 0;
                if (n.vecArgs.size() > 1) {
                    Value k;
                    st = scalarArg(n, 1, &k);
                    if (st != EvalStatus::Ok) return st;
                    if (k.kind != ValueKind::Number || k.dNum < 0.0 || k.dNum > 10.0 || std::floor(k.dNum) != k.dNum)
                        return failConfig(n, QCoreApplication::translate("Expr", "round 的小数位数要是 0–10 的整数"));
                    nDigits = static_cast<int>(k.dNum);
                }
                const double dScale = std::pow(10.0, nDigits);
                const double d = std::round(x.dNum * dScale) / dScale;   // std::round：一半远离零
                if (!std::isfinite(d)) return fail(n, QCoreApplication::translate("Expr", "round 的结果不是有限数"));
                *pOut = Value::number(d);
                return EvalStatus::Ok;
            }
            case Func::Min:
            case Func::Max:
            case Func::Sum:
            case Func::Avg: {
                std::vector<double> vec;
                const EvalStatus st = collectNumbers(n, &vec);
                if (st != EvalStatus::Ok) return st;
                double d = vec.front();
                if (n.func == Func::Min) { for (double e : vec) d = std::min(d, e); }
                else if (n.func == Func::Max) { for (double e : vec) d = std::max(d, e); }
                else {
                    d = 0.0;
                    for (double e : vec) d += e;
                    if (n.func == Func::Avg) d /= static_cast<double>(vec.size());
                }
                if (!std::isfinite(d)) return fail(n, QCoreApplication::translate("Expr", "%1 的结果不是有限数").arg(n.strText));
                *pOut = Value::number(d);
                return EvalStatus::Ok;
            }
            case Func::Count: {
                Value v;
                const EvalStatus st = eval(n.vecArgs[0], Want::List, &v);
                if (st != EvalStatus::Ok) return st;
                *pOut = Value::number(v.kind == ValueKind::List ? static_cast<double>(v.vecList.size()) : 1.0);
                return EvalStatus::Ok;
            }
            case Func::Contains:
            case Func::Regex: {
                Value s;
                EvalStatus st = scalarArg(n, 0, &s);
                if (st != EvalStatus::Ok) return st;
                Value p;
                st = scalarArg(n, 1, &p);
                if (st != EvalStatus::Ok) return st;
                if (s.kind != ValueKind::Text || p.kind != ValueKind::Text) return failConfig(n, QCoreApplication::translate("Expr", "%1 的两个参数都要是文字").arg(n.strText));
                if (n.func == Func::Contains) { *pOut = Value::boolean(s.strText.contains(p.strText)); return EvalStatus::Ok; }
                const QRegularExpression re(p.strText);
                if (!re.isValid()) return failConfig(n, QCoreApplication::translate("Expr", "正则写错了：%1").arg(re.errorString()));
                *pOut = Value::boolean(re.match(s.strText).hasMatch());   // 部分匹配：要整段匹配自己加 ^ $
                return EvalStatus::Ok;
            }
        }
        return failConfig(n, QCoreApplication::translate("Expr", "内部错误：未知函数"));
    }

    const std::vector<Node>&  m_nodes;
    const QVector<Reference>& m_refs;
    const Resolver&           m_fn;
    Error*                    m_pErr;
};
}  // namespace

EvalStatus Program::evaluate(const Resolver& fnResolve, Value* pOut, Error* pErr) const {
    if (m_nRoot < 0) {
        if (pErr) { pErr->nLine = 0; pErr->nCol = 0; pErr->strMessage = QCoreApplication::translate("Expr", "表达式没编译"); pErr->bConfig = true; }
        return EvalStatus::Error;
    }
    Value v;
    Evaluator ev(m_vecNodes, m_vecRefs, fnResolve, pErr);
    const EvalStatus st = ev.eval(m_nRoot, Want::Scalar, &v);   // 顶层按标量处：一个引用要恰好一个值
    if (st == EvalStatus::Ok && pOut) *pOut = std::move(v);
    return st;
}

// ============================== 引用抽取与改名跟随 ==============================
QVector<Reference> referencesIn(const QString& strText) {
    // 20260929 ZJH 不走完整词法（语法错也要抽）：只认字符串字面量（跳过）与花括号
    QVector<Reference> vec;
    int n = 0;
    while (n < strText.size()) {
        const QChar c = strText.at(n);
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            int k = n + 1;
            while (k < strText.size() && strText.at(k) != c && strText.at(k) != QLatin1Char('\n')) k += strText.at(k) == QLatin1Char('\\') ? 2 : 1;
            n = k + 1;
            continue;
        }
        if (c == QLatin1Char('{')) {
            int k = n + 1;
            while (k < strText.size() && strText.at(k) != QLatin1Char('}') && strText.at(k) != QLatin1Char('{') && strText.at(k) != QLatin1Char('\n')) ++k;
            if (k < strText.size() && strText.at(k) == QLatin1Char('}')) {
                Reference ref;
                if (splitRef(strText.mid(n + 1, k - n - 1), &ref.strNode, &ref.strField, nullptr)) {
                    ref.strKey = ref.strNode + QLatin1Char('.') + ref.strField;
                    ref.nStart = n;
                    ref.nLength = k + 1 - n;
                    vec.push_back(ref);
                }
                n = k + 1;
                continue;
            }
            n = k;   // 没收尾 / 里面又碰到花括号：从那里接着扫
            continue;
        }
        ++n;
    }
    return vec;
}

QString renameReferences(const QString& strText, const std::function<QString(const QString& strNode)>& fnRename) {
    // 20260929 ZJH 只重写改了名的那几处（按规范写法 {新名.字段}），别处原文照抄
    const QVector<Reference> refs = referencesIn(strText);
    QString out;
    int nLast = 0;
    for (const Reference& ref : refs) {
        const QString strNew = fnRename ? fnRename(ref.strNode) : ref.strNode;
        if (strNew == ref.strNode) continue;
        out += strText.mid(nLast, ref.nStart - nLast);
        out += QLatin1Char('{') + strNew + QLatin1Char('.') + ref.strField + QLatin1Char('}');
        nLast = ref.nStart + ref.nLength;
    }
    out += strText.mid(nLast);
    return out;
}

}
