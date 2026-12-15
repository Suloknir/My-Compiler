#ifndef IMPLEMENTATION_HPP
#define IMPLEMENTATION_HPP

#include <print>
#include <stack>
#include <map>
#include <vector>
#include <cstdint>
#include <fstream>
#include <string>
#define INFILE_ERROR 1
#define OUTFILE_ERROR 2

extern "C" int yylex();
extern "C" int yyerror(const char *msg, ...);

extern int yylineno;

[[noreturn]] inline void semanticError(const std::string &message)
{
    std::println("Error [Ln {}]: {}", yylineno, message);
    exit(1);
}

enum class DataType : uint8_t
{
    INT,
    REAL,
    STRING,
};

struct Symbol
{
    DataType type;
    std::string initialValue;
    size_t arraySize; // 0 = not an array
};

enum class OperandKind : uint8_t
{
    CONSTANT,
    VARIABLE,
    TEMPORARY,
};

struct Operand
{
    OperandKind kind;
    DataType type;
    std::string value;
};

struct FloatComparison
{
    std::string instruction; // c.eq.s, c.lt.s or c.le.s
    bool swapOperands; // if true: a > b is checked as b < a
    std::string branch; // bc1f or bc1t
};

struct ForLoop
{
    std::string conditionalLabel;
    std::string endLabel;
    size_t incrementStart = 0;
    std::vector<std::string> incrementCode;
};

inline std::stack<ForLoop> forStack;
inline std::stack<Operand> valueStack;
inline std::stack<std::string> labelStack;
inline std::map<std::string, Symbol> symbols;
inline std::vector<std::string> code;
inline std::map<std::string, std::string> realConstants; /// literal -> name in .data

inline std::string newStringConstant(const std::string &literal)
{
    static size_t counter = 1;
    std::string name = "str." + std::to_string(counter++);
    symbols.insert({name, Symbol{DataType::STRING, literal, 0}});
    return name;
}

inline std::string newRealConstant(const std::string &literal)
{
    auto it = realConstants.find(literal);
    if (it != realConstants.end())
        return it->second;

    static size_t counter = 1;
    std::string name = "f_var." + std::to_string(counter++);
    symbols.insert({name, Symbol{DataType::REAL, literal, 0}});
    realConstants.insert({literal, name});
    return name;
}

inline void writeDataSection(std::ofstream &outFile)
{
    outFile << ".data\n";
    for (auto &[name, symbol] : symbols)
    {
        const bool isStringVariable = symbol.type == DataType::STRING && symbol.initialValue.empty();
        if (symbol.arraySize > 0)
            outFile << "\t" << name << ":\t.space " << symbol.arraySize * 4 << "\n";
        else if (symbol.type == DataType::INT || isStringVariable)
            outFile << "\t" << name << ":\t.word 0\n";
        else if (symbol.type == DataType::REAL)
        {
            std::string value = symbol.initialValue.empty() ? "0.0" : symbol.initialValue;
            outFile << "\t" << name << ":\t.float " << value << "\n";
        }
    }
    for (auto &[name, symbol] : symbols)
    {
        if (symbol.type == DataType::STRING && !symbol.initialValue.empty())
            outFile << "\t" << name << ":\t.asciiz " << symbol.initialValue << "\n";
    }
}

inline std::string newLabel()
{
    static size_t counter = 1;
    return "LBL." + std::to_string(counter++);
}

inline void addSymbol(const std::string &name, DataType type);

inline std::string newTemp(DataType type)
{
    static size_t counter = 1;
    std::string name = "result." + std::to_string(counter++);
    addSymbol(name, type);
    return name;
}

inline void loadToFloatRegister(const Operand &op, const std::string &reg)
{
    code.push_back("l.s " + reg + ", " + op.value);
}

inline void loadToRegister(const Operand &op, const std::string &reg)
{
    if (op.kind == OperandKind::CONSTANT)
        code.push_back("li " + reg + ", " + op.value);
    else
        code.push_back("lw " + reg + ", " + op.value);
}

inline void emitConditionalJumpTo(const std::string &comparison, const std::string &falseLabel)
{
    static const std::map<std::string, std::string> intBranches{
        {"==", "bne"},
        {"!=", "beq"},
        {"<", "bge"},
        {">", "ble"},
        {"<=", "bgt"},
        {">=", "blt"},
    };

    static const std::map<std::string, FloatComparison> floatComparisons{
        {"==", {"c.eq.s", false, "bc1f"}},
        {"!=", {"c.eq.s", false, "bc1t"}},
        {"<", {"c.lt.s", false, "bc1f"}},
        {">", {"c.lt.s", true, "bc1f"}},
        {"<=", {"c.le.s", false, "bc1f"}},
        {">=", {"c.le.s", true, "bc1f"}},
    };

    Operand rightArg = valueStack.top();
    valueStack.pop();
    Operand leftArg = valueStack.top();
    valueStack.pop();

    if (leftArg.type != rightArg.type || leftArg.type == DataType::STRING)
        semanticError("cannot compare values of a different type");

    if (leftArg.type == DataType::INT)
    {
        loadToRegister(leftArg, "$t0");
        loadToRegister(rightArg, "$t1");
        code.push_back(intBranches.at(comparison) + " $t0, $t1, " + falseLabel);
    }
    else
    {
        const FloatComparison &cmp = floatComparisons.at(comparison);
        loadToFloatRegister(leftArg, "$f0");
        loadToFloatRegister(rightArg, "$f1");
        if (cmp.swapOperands)
            code.push_back(cmp.instruction + " $f1, $f0");
        else
            code.push_back(cmp.instruction + " $f0, $f1");
        code.push_back(cmp.branch + " " + falseLabel);
    }
}

inline void emitConditionalJump(const std::string &comparison)
{
    std::string falseLabel = newLabel();
    emitConditionalJumpTo(comparison, falseLabel);
    labelStack.push(falseLabel);
}

inline void emitCast(DataType targetType)
{
    Operand value = valueStack.top();
    valueStack.pop();

    if (value.type == targetType)
    {
        valueStack.push(value);
        return;
    }
    if (value.type == DataType::STRING || targetType == DataType::STRING)
        semanticError("cannot cast between string and a number");

    Operand result{OperandKind::TEMPORARY, targetType, newTemp(targetType)};

    if (targetType == DataType::REAL)
    {
        loadToRegister(value, "$t0");
        code.emplace_back("mtc1 $t0, $f0");
        code.emplace_back("cvt.s.w $f0, $f0");
        code.push_back("s.s $f0, " + result.value);
    }
    else
    {
        loadToFloatRegister(value, "$f0");
        code.emplace_back("trunc.w.s $f0, $f0");
        code.emplace_back("mfc1 $t0, $f0");
        code.push_back("sw $t0, " + result.value);
    }

    valueStack.push(result);
}

inline void emitLabel(const std::string &label)
{
    code.push_back(label + ":");
}

inline void emitElse()
{
    std::string endLabel = newLabel();
    code.push_back("b " + endLabel);
    emitLabel(labelStack.top());
    labelStack.pop();
    labelStack.push(endLabel);
}

inline void emitIfEnd()
{
    emitLabel(labelStack.top());
    labelStack.pop();
}

inline void emitForStart()
{
    ForLoop loop;
    loop.conditionalLabel = newLabel();
    loop.endLabel = newLabel();
    emitLabel(loop.conditionalLabel);
    forStack.push(loop);
}

inline void emitForCondition(const std::string &comparison)
{
    emitConditionalJumpTo(comparison, forStack.top().endLabel);
}

inline void beginForIncrement()
{
    forStack.top().incrementStart = code.size();
}

// cut the increment out of the code to paste after the body
inline void endForIncrement()
{
    ForLoop &loop = forStack.top();
    auto start = code.begin() + static_cast<long long>(loop.incrementStart);
    loop.incrementCode.assign(start, code.end());
    code.erase(start, code.end());
}

inline void emitForEnd()
{
    ForLoop &loop = forStack.top();
    code.insert(code.end(), loop.incrementCode.begin(), loop.incrementCode.end());
    code.push_back("b " + loop.conditionalLabel);
    emitLabel(loop.endLabel);
    forStack.pop();
}

inline DataType getVariableType(const std::string &name);

inline void emitIncrement(const std::string &name, const std::string &asmOp)
{
    const DataType type = getVariableType(name);
    switch (type)
    {
        case DataType::INT:
            code.push_back("lw $t0, " + name);
            code.push_back(asmOp + "i $t0, $t0, 1");
            code.push_back("sw $t0, " + name);
            break;
        case DataType::REAL:
            code.push_back("l.s $f0, " + name);
            code.push_back("l.s $f1, " + newRealConstant("1.0"));
            code.push_back(asmOp + ".s $f0, $f0, $f1");
            code.push_back("s.s $f0, " + name);
            break;
        default:
            semanticError(std::string("unsupported datatype for ") + (asmOp == "add" ? "incrementation" : "decrementation"));
    }
}

inline void addSymbol(const std::string &name, DataType type)
{
    symbols.insert({name, Symbol{type, "", 0}});
}

inline DataType getVariableType(const std::string &name)
{
    auto it = symbols.find(name);
    if (it == symbols.end())
        semanticError("use of undeclared identifier '" + name + "'");
    if (it->second.arraySize > 0)
        semanticError("'" + name + "' is an array, use " + name + "[index]");
    return it->second.type;
}

inline void declareVariable(const std::string &name, DataType type)
{
    if (symbols.contains(name))
        semanticError("redefinition of '" + name + "'");
    addSymbol(name, type);
}

inline const Symbol &getArray(const std::string &name)
{
    auto it = symbols.find(name);
    if (it == symbols.end())
        semanticError("use of undeclared identifier '" + name + "'");
    if (it->second.arraySize == 0)
        semanticError("'" + name + "' is not an array");
    return it->second;
}

inline void declareArray(const std::string &name, DataType type, int size)
{
    if (type == DataType::STRING)
        semanticError("arrays of strings are not supported");
    if (size <= 0)
        semanticError("'" + name + "' declared as an array with non positive size");
    if (symbols.contains(name))
        semanticError("redefinition of '" + name + "'");
    symbols.insert({name, Symbol{type, "", static_cast<size_t>(size)}});
}

inline void emitElementAddress(const std::string &name, const Operand &index)
{
    const Symbol &array = getArray(name);
    if (index.type != DataType::INT)
        semanticError("array index is not an integer");
    if (index.kind == OperandKind::CONSTANT)
    {
        int value = std::stoi(index.value);
        if (value < 0 || static_cast<size_t>(value) >= array.arraySize)
            semanticError("index " + index.value + " is out of bounds of '" + name + "'");
    }

    loadToRegister(index, "$t2");
    code.emplace_back("sll $t2, $t2, 2");
    code.push_back("la $t1, " + name);
    code.emplace_back("add $t1, $t1, $t2");
}

inline void emitArrayLoad(const std::string &name)
{
    Operand index = valueStack.top();
    valueStack.pop();

    DataType type = getArray(name).type;
    Operand result{OperandKind::TEMPORARY, type, newTemp(type)};

    emitElementAddress(name, index);
    if (type == DataType::INT)
    {
        code.emplace_back("lw $t0, 0($t1)");
        code.push_back("sw $t0, " + result.value);
    }
    else
    {
        code.emplace_back("l.s $f0, 0($t1)");
        code.push_back("s.s $f0, " + result.value);
    }
    valueStack.push(result);
}

inline void emitArrayStore(const std::string &name)
{
    Operand value = valueStack.top();
    valueStack.pop();
    Operand index = valueStack.top();
    valueStack.pop();

    DataType type = getArray(name).type;
    if (value.type != type)
        semanticError("cannot assign a value of a different type to an element of '" + name + "'");

    if (type == DataType::INT)
        loadToRegister(value, "$t0");
    else
        loadToFloatRegister(value, "$f0");

    emitElementAddress(name, index);

    if (type == DataType::INT)
        code.emplace_back("sw $t0, 0($t1)");
    else
        code.emplace_back("s.s $f0, 0($t1)");
}

inline DataType resultType(const Operand &left, const Operand &right)
{
    if (left.type == right.type && left.type != DataType::STRING)
        return left.type;
    semanticError("cannot assign a value of a different type");
}

inline void emitAssignment(const std::string &name, const Operand &value)
{
    const DataType targetType = getVariableType(name);
    if (targetType != value.type)
    {
        std::println("Target Type: {}, Value Type: {}",
            std::to_string((unsigned)targetType),
            std::to_string((unsigned)value.type));
        semanticError("cannot assign a value of a different type to '" + name + "'");
    }
    switch (value.type)
    {
        case DataType::INT:
            loadToRegister(value, "$t0");
            code.push_back("sw $t0, " + name);
            break;
        case DataType::REAL:
            loadToFloatRegister(value, "$f0");
            code.push_back("s.s $f0, " + name);
            break;
        case DataType::STRING:
            if (value.kind == OperandKind::CONSTANT)
                code.push_back("la $t0, " + value.value);
            else
                code.push_back("lw $t0, " + value.value);
            code.push_back("sw $t0, " + name);
            break;
    }
}

inline void emitDeclaration(const std::string &name, DataType type)
{
    declareVariable(name, type);
    if (type == DataType::STRING)
    {
        Operand empty{OperandKind::CONSTANT, DataType::STRING, newStringConstant("\"\"")};
        emitAssignment(name, empty);
    }
}

inline void emitTriple(const std::string &asmOp)
{
    Operand rightArg = valueStack.top();
    valueStack.pop();
    Operand leftArg = valueStack.top();
    valueStack.pop();

    DataType type = resultType(leftArg, rightArg);
    Operand result{OperandKind::TEMPORARY, type, newTemp(type)};
    valueStack.push(result);

    switch (type)
    {
        case DataType::INT:
            loadToRegister(leftArg, "$t0");
            loadToRegister(rightArg, "$t1");
            code.push_back(asmOp + " $t0, $t0, $t1");
            code.push_back("sw $t0, " + result.value);
            break;
        case DataType::REAL:
            loadToFloatRegister(leftArg, "$f0");
            loadToFloatRegister(rightArg, "$f1");
            code.push_back(asmOp + ".s $f0, $f0, $f1");
            code.push_back("s.s $f0, " + result.value);
            break;
        default:
            std::println("expression containts unsupported data type");
    }

    // std::println("Bison: {} = {} {} {}", result.value, leftArg.value, asmOp, rightArg.value);
}

inline void emitPrint(const Operand &op)
{
    switch (op.type)
    {
        case DataType::INT:
            loadToRegister(op, "$a0");
            code.emplace_back("li $v0, 1");
            break;
        case DataType::REAL:
            code.push_back("l.s $f12, " + op.value);
            code.emplace_back("li $v0, 2");
            break;
        case DataType::STRING:
            if (op.kind == OperandKind::CONSTANT)
                code.push_back("la $a0, " + op.value);
            else
                code.push_back("lw $a0, " + op.value);
            code.emplace_back("li $v0, 4");
            break;
    }
    code.emplace_back("syscall");
}

inline void emitPrintln(const Operand &op)
{
    emitPrint(op);
    code.emplace_back("li $a0, 10");
    code.emplace_back("li $v0, 11");
    code.emplace_back("syscall");
}

inline void emitRead(const std::string &name)
{
    DataType type = getVariableType(name);
    switch (type)
    {
        case DataType::INT:
            code.emplace_back("li $v0, 5");
            code.emplace_back("syscall");
            code.push_back("sw $v0, " + name);
            break;
        case DataType::REAL:
            code.emplace_back("li $v0, 6");
            code.emplace_back("syscall");
            code.push_back("s.s $f0, " + name);
            break;
        case DataType::STRING:
            semanticError("read to a string data type is not supported");
            break;
    }
}

#endif // IMPLEMENTATION_HPP
