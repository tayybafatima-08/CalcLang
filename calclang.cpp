
// =================================================================
// CalcLang — a terminal-based mathematical expression REPL
//
// Features:
//   - Arithmetic with correct precedence/associativity: + - * / ^ ()
//   - Variables: let <name> = <expr>
//   - ans keyword (last result)
//   - History: history / recall <n> / clear
//   - Functions: sin, cos, tan, sqrt, abs
//   - diff <expr> at <value>   -> numerical derivative (finite diff)
//   - save <file> / load <file> -> persist variables to/from disk
//   - help                     -> usage summary
//
// Build: g++ -std=c++17 -Wall -Wextra calclang.cpp -o calclang
// Run:   ./calclang
// =================================================================

#include <iostream>
#include <iomanip>
#include <sstream>
#include <fstream>
#include <string>
#include <map>
#include <vector>
#include <stdexcept>
#include <cctype>
#include <cmath>

using namespace std;

// Errors

class CalcLangError : public runtime_error {
public:
    explicit CalcLangError(const string& msg) : runtime_error(msg) {}
};

class LexerError : public CalcLangError {
public:
    explicit LexerError(const string& msg)
        : CalcLangError("Lexer error: " + msg) {
    }
};

class SyntaxError : public CalcLangError {
public:
    explicit SyntaxError(const string& msg)
        : CalcLangError("Syntax error: " + msg) {
    }
};

class UndefinedVariableError : public CalcLangError {
public:
    explicit UndefinedVariableError(const string& name)
        : CalcLangError("Undefined variable '" + name + "'. Use 'let " + name + " = <value>' to define it.") {
    }
};

class DivisionByZeroError : public CalcLangError {
public:
    DivisionByZeroError() : CalcLangError("Division by zero") {}
};

class UnknownFunctionError : public CalcLangError {
public:
    explicit UnknownFunctionError(const string& name)
        : CalcLangError("Unknown function '" + name + "'. Available: sin, cos, tan, sqrt, abs") {
    }
};

class HistoryError : public CalcLangError {
public:
    explicit HistoryError(const string& msg)
        : CalcLangError("History error: " + msg) {
    }
};

class FileIOError : public CalcLangError {
public:
    explicit FileIOError(const string& msg)
        : CalcLangError("File error: " + msg) {
    }
};

// Token

enum class TokenType {
    NUMBER,
    IDENTIFIER,
    PLUS, MINUS, STAR, SLASH, CARET,
    LPAREN, RPAREN,
    EQUALS,
    LET,
    END
};

struct Token {
    TokenType type;
    double numValue = 0.0;
    string text;
};

// Lexer — string -> token stream

class Lexer {
public:
    explicit Lexer(const string& input) : text(input), pos(0) {}

    Token next() {
        skipWhitespace();

        if (pos >= text.length()) {
            Token tok;
            tok.type = TokenType::END;
            return tok;
        }

        char c = text[pos];

        if (isdigit(static_cast<unsigned char>(c))) {
            return readNumber();
        }

        if (isalpha(static_cast<unsigned char>(c))) {
            return readIdentifierOrKeyword();
        }

        Token tok;
        switch (c) {
        case '+': tok.type = TokenType::PLUS;   break;
        case '-': tok.type = TokenType::MINUS;  break;
        case '*': tok.type = TokenType::STAR;   break;
        case '/': tok.type = TokenType::SLASH;  break;
        case '^': tok.type = TokenType::CARET;  break;
        case '(': tok.type = TokenType::LPAREN; break;
        case ')': tok.type = TokenType::RPAREN; break;
        case '=': tok.type = TokenType::EQUALS; break;
        default:
            throw LexerError(string("unexpected character '") + c + "'");
        }
        pos++;
        return tok;
    }

    Token peek() {
        size_t savedPos = pos;
        Token tok = next();
        pos = savedPos;
        return tok;
    }

private:
    string text;
    size_t pos;

    void skipWhitespace() {
        while (pos < text.length() && isspace(static_cast<unsigned char>(text[pos]))) {
            pos++;
        }
    }

    Token readNumber() {
        size_t start = pos;

        while (pos < text.length() && isdigit(static_cast<unsigned char>(text[pos]))) {
            pos++;
        }

        if (pos < text.length() && text[pos] == '.') {
            pos++;
            while (pos < text.length() && isdigit(static_cast<unsigned char>(text[pos]))) {
                pos++;
            }
        }

        string numStr = text.substr(start, pos - start);

        Token tok;
        tok.type = TokenType::NUMBER;
        tok.numValue = stod(numStr);
        return tok;
    }

    Token readIdentifierOrKeyword() {
        size_t start = pos;

        while (pos < text.length() && isalpha(static_cast<unsigned char>(text[pos]))) {
            pos++;
        }

        string word = text.substr(start, pos - start);

        Token tok;
        if (word == "let") {
            tok.type = TokenType::LET;
        }
        else {
            tok.type = TokenType::IDENTIFIER;
            tok.text = word;
        }
        return tok;
    }
};

// VariableStore — encapsulates name -> value mapping

class VariableStore {
public:
    void set(const string& name, double value) {
        variables[name] = value;
    }

    double get(const string& name) const {
        auto it = variables.find(name);
        if (it == variables.end()) {
            throw UndefinedVariableError(name);
        }
        return it->second;
    }

    bool has(const string& name) const {
        return variables.find(name) != variables.end();
    }

    // Needed for save/load and "vars" listing
    const map<string, double>& all() const {
        return variables;
    }

    size_t count() const {
        return variables.size();
    }

private:
    map<string, double> variables;
};

// HistoryManager — logs evaluated expressions

struct HistoryEntry {
    string expression;
    double result;
};

class HistoryManager {
public:
    void add(const string& expr, double result) {
        entries.push_back({ expr, result });
    }

    void printAll() const {
        if (entries.empty()) {
            cout << "  (no history yet)\n";
            return;
        }
        for (size_t i = 0; i < entries.size(); i++) {
            cout << "  [" << (i + 1) << "]  "
                << entries[i].expression << "  =  "
                << fixed << setprecision(3) << entries[i].result
                << "\n";
        }
    }

    double recall(int index) const {
        if (index < 1 || static_cast<size_t>(index) > entries.size()) {
            throw HistoryError("no entry at index " + to_string(index) +
                " (history has " + to_string(entries.size()) + " entries)");
        }
        return entries[index - 1].result;
    }

    bool empty() const {
        return entries.empty();
    }

    void clear() {
        entries.clear();
    }

private:
    vector<HistoryEntry> entries;
};

// =================================================================
// Parser — recursive descent: tokens -> numeric result
//
// Grammar (highest to lowest precedence):
//   expression := term (('+' | '-') term)*
//   term       := power (('*' | '/') power)*
//   power      := unary ('^' power)?      // right-associative
//   unary      := '-' unary | primary
//   primary    := NUMBER | '(' expression ')' | IDENTIFIER ('(' expression ')')?
// =================================================================

class Parser {
public:
    Parser(Lexer& lexer, VariableStore& store, double lastAns)
        : lexer(lexer), store(store), ans(lastAns) {
        currentToken = lexer.next();
    }

    // Entry point: handles "let x = ..." or a plain expression
    double parseStatement() {
        if (currentToken.type == TokenType::LET) {
            advance();

            if (currentToken.type != TokenType::IDENTIFIER) {
                throw SyntaxError("expected a variable name after 'let'");
            }
            string varName = currentToken.text;
            advance();

            expect(TokenType::EQUALS, "'=' after variable name");

            double value = parseExpression();
            expectEnd();

            store.set(varName, value);
            return value;
        }

        double result = parseExpression();
        expectEnd();
        return result;
    }

    // Used by the "diff" command: parse a bare expression string,
    // substituting a given value for a given variable name.
    static double evaluateWithSubstitution(const string& exprText,
        const string& varName,
        double varValue,
        VariableStore& store,
        double lastAns) {
        // Temporarily shadow the variable so it resolves to varValue
        // without permanently overwriting any existing value.
        bool hadVar = store.has(varName);
        double oldValue = hadVar ? store.get(varName) : 0.0;

        store.set(varName, varValue);

        Lexer lexer(exprText);
        Parser parser(lexer, store, lastAns);
        double result = parser.parseExpression();
        parser.expectEnd();

        if (hadVar) {
            store.set(varName, oldValue);
        }
        return result;
    }

    double parseExpression() {
        double result = parseTerm();

        while (currentToken.type == TokenType::PLUS ||
            currentToken.type == TokenType::MINUS) {
            TokenType op = currentToken.type;
            advance();
            double rhs = parseTerm();
            result = (op == TokenType::PLUS) ? (result + rhs) : (result - rhs);
        }
        return result;
    }

    void expectEnd() {
        if (currentToken.type != TokenType::END) {
            throw SyntaxError("unexpected extra input after expression");
        }
    }

private:
    Lexer& lexer;
    VariableStore& store;
    double ans;
    Token currentToken;

    void advance() {
        currentToken = lexer.next();
    }

    void expect(TokenType type, const string& what) {
        if (currentToken.type != type) {
            throw SyntaxError("expected " + what);
        }
        advance();
    }

    double parseTerm() {
        double result = parsePower();

        while (currentToken.type == TokenType::STAR ||
            currentToken.type == TokenType::SLASH) {
            TokenType op = currentToken.type;
            advance();
            double rhs = parsePower();

            if (op == TokenType::STAR) {
                result = result * rhs;
            }
            else {
                if (rhs == 0.0) {
                    throw DivisionByZeroError();
                }
                result = result / rhs;
            }
        }
        return result;
    }

    double parsePower() {
        double base = parseUnary();

        if (currentToken.type == TokenType::CARET) {
            advance();
            double exponent = parsePower();   // right-associative via recursion
            return pow(base, exponent);
        }
        return base;
    }

    double parseUnary() {
        if (currentToken.type == TokenType::MINUS) {
            advance();
            return -parseUnary();
        }
        return parsePrimary();
    }

    double parsePrimary() {
        if (currentToken.type == TokenType::NUMBER) {
            double value = currentToken.numValue;
            advance();
            return value;
        }

        if (currentToken.type == TokenType::LPAREN) {
            advance();
            double result = parseExpression();
            expect(TokenType::RPAREN, "')' to close '('");
            return result;
        }

        if (currentToken.type == TokenType::IDENTIFIER) {
            string name = currentToken.text;
            advance();

            // Function call: name(expr)
            if (currentToken.type == TokenType::LPAREN) {
                advance();
                double arg = parseExpression();
                expect(TokenType::RPAREN, "')' to close function call");
                return evaluateFunction(name, arg);
            }

            if (name == "ans") {
                return ans;
            }

            return store.get(name);
        }

        throw SyntaxError("unexpected token in expression");
    }

    double evaluateFunction(const string& name, double arg) {
        if (name == "sin")  return sin(arg);
        if (name == "cos")  return cos(arg);
        if (name == "tan")  return tan(arg);
        if (name == "sqrt") {
            if (arg < 0.0) throw CalcLangError("sqrt of a negative number (" +
                to_string(arg) + ")");
            return sqrt(arg);
        }
        if (name == "abs")  return fabs(arg);

        throw UnknownFunctionError(name);
    }
};

// Calculator — owns everything, runs the REPL loop

class Calculator {
public:
    void run() {
        printBanner();

        string line;
        while (true) {
            cout << ">> ";
            if (!getline(cin, line)) {
                cout << "\n";
                break;   // EOF (Ctrl+D)
            }

            line = trim(line);
            if (line.empty()) continue;

            if (line == "exit" || line == "quit") {
                break;
            }

            try {
                processLine(line);
            }
            catch (const CalcLangError& e) {
                cout << "  ! " << e.what() << "\n";
            }
            catch (const exception& e) {
                cout << "  ! Unexpected error: " << e.what() << "\n";
            }
        }

        cout << "Goodbye.\n";
    }

private:
    VariableStore store;
    HistoryManager history;
    double lastAns = 0.0;

    // Small string helpers

    static string trim(const string& s) {
        size_t start = s.find_first_not_of(" \t");
        if (start == string::npos) return "";
        size_t end = s.find_last_not_of(" \t");
        return s.substr(start, end - start + 1);
    }

    static bool startsWith(const string& s, const string& prefix) {
        return s.rfind(prefix, 0) == 0;
    }

    // UI text

    void printBanner() {
        cout << "===========================================\n";
        cout << "  CalcLang \n";
        cout << "  type 'help' for commands, 'exit' to quit\n";
        cout << "===========================================\n";
    }

    void printHelp() {
        cout <<
            "  Arithmetic:   2 + 3 * (4 - 1) ^ 2\n"
            "  Variables:    let x = 5\n"
            "  Last result:  ans\n"
            "  Functions:    sin(x) cos(x) tan(x) sqrt(x) abs(x)\n"
            "  Derivative:   diff <expr> at <value>\n"
            "                  e.g.  diff x^2 + sin(x) at 1.5\n"
            "  History:      history | recall <n> | clear\n"
            "  Variables ls: vars\n"
            "  Persistence:  save <file> | load <file>\n"
            "  Quit:         exit | quit\n";
    }

    void printResult(double value) {
        cout << "   = " << fixed << setprecision(3) << value << "\n";
    }

    // Command routing

    bool tryHandleCommand(const string& line) {
        if (line == "help") {
            printHelp();
            return true;
        }

        if (line == "history") {
            history.printAll();
            return true;
        }

        if (line == "clear") {
            history.clear();
            cout << "  history cleared\n";
            return true;
        }

        if (line == "vars") {
            printVars();
            return true;
        }

        if (startsWith(line, "recall")) {
            handleRecall(line);
            return true;
        }

        if (startsWith(line, "diff")) {
            handleDiff(line);
            return true;
        }

        if (startsWith(line, "save")) {
            handleSave(line);
            return true;
        }

        if (startsWith(line, "load")) {
            handleLoad(line);
            return true;
        }

        return false;
    }

    void printVars() {
        if (store.count() == 0) {
            cout << "  (no variables defined)\n";
            return;
        }
        for (const auto& [name, value] : store.all()) {
            cout << "  " << name << " = "
                << fixed << setprecision(3) << value << "\n";
        }
    }

    void handleRecall(const string& line) {
        istringstream iss(line);
        string word;
        int index;
        iss >> word;   // "recall"
        if (!(iss >> index)) {
            throw SyntaxError("usage: recall <n>");
        }
        double result = history.recall(index);
        printResult(result);
    }

    // "diff <expr> at <value>" — central difference numerical derivative
    void handleDiff(const string& line) {
        string rest = line.substr(4);   // strip "diff"
        size_t atPos = rest.rfind(" at ");
        if (atPos == string::npos) {
            throw SyntaxError("usage: diff <expr> at <value>  e.g. diff x^2 at 3");
        }

        string exprText = trim(rest.substr(0, atPos));
        string valueText = trim(rest.substr(atPos + 4));

        if (exprText.empty()) {
            throw SyntaxError("missing expression before 'at'");
        }

        double point;
        try {
            size_t consumed;
            point = stod(valueText, &consumed);
            if (consumed != valueText.length()) {
                throw invalid_argument("trailing characters");
            }
        }
        catch (...) {
            throw SyntaxError("expected a number after 'at', got '" + valueText + "'");
        }

        const string var = "x";
        const double h = 1e-5;

        double fPlus = Parser::evaluateWithSubstitution(exprText, var, point + h, store, lastAns);
        double fMinus = Parser::evaluateWithSubstitution(exprText, var, point - h, store, lastAns);

        double derivative = (fPlus - fMinus) / (2 * h);

        lastAns = derivative;
        history.add(line, derivative);
        cout << "   d/dx [" << exprText << "] at x=" << valueText
            << "  =  " << fixed << setprecision(6) << derivative << "\n";
    }

    void handleSave(const string& line) {
        istringstream iss(line);
        string word, filename;
        iss >> word;   // "save"
        if (!(iss >> filename)) {
            throw SyntaxError("usage: save <filename>");
        }

        ofstream out(filename);
        if (!out) {
            throw FileIOError("could not open '" + filename + "' for writing");
        }

        for (const auto& [name, value] : store.all()) {
            out << name << " = " << setprecision(15) << value << "\n";
        }
        out.close();

        cout << "  saved " << store.count() << " variable(s) to '" << filename << "'\n";
    }

    void handleLoad(const string& line) {
        istringstream iss(line);
        string word, filename;
        iss >> word;   // "load"
        if (!(iss >> filename)) {
            throw SyntaxError("usage: load <filename>");
        }

        ifstream in(filename);
        if (!in) {
            throw FileIOError("could not open '" + filename + "' for reading");
        }

        size_t loadedCount = 0;
        string fileLine;
        while (getline(in, fileLine)) {
            fileLine = trim(fileLine);
            if (fileLine.empty()) continue;

            size_t eq = fileLine.find('=');
            if (eq == string::npos) continue;   // skip malformed lines

            string name = trim(fileLine.substr(0, eq));
            string valueStr = trim(fileLine.substr(eq + 1));

            try {
                double value = stod(valueStr);
                store.set(name, value);
                loadedCount++;
            }
            catch (...) {
                continue;   // skip lines that don't parse as a valid number
            }
        }

        cout << "  loaded " << loadedCount << " variable(s) from '" << filename << "'\n";
    }

    // Main expression path

    void processLine(const string& line) {
        if (tryHandleCommand(line)) {
            return;
        }

        Lexer lexer(line);
        Parser parser(lexer, store, lastAns);
        double result = parser.parseStatement();

        lastAns = result;
        history.add(line, result);
        printResult(result);
    }
};


int main() {
    Calculator calc;
    calc.run();
    return 0;
}