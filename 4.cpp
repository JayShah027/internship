#include <iostream>
#include <sstream>
#include <string>
#include <cctype>
#include <stdexcept>
#include <vector>

// -------- Tokenizer --------
enum class TokenType { NUMBER, PLUS, MINUS, MUL, DIV, LPAREN, RPAREN, END };

struct Token {
    TokenType type;
    double value; // only for NUMBER
};

class Lexer {
public:
    explicit Lexer(const std::string &text) : text(text), pos(0) {}

    Token getNextToken() {
        while (pos < text.size()) {
            char c = text[pos];

            if (isspace(c)) { ++pos; continue; }

            if (isdigit(c) || c == '.') {
                return number();
            }

            ++pos;
            switch (c) {
                case '+': return {TokenType::PLUS, 0};
                case '-': return {TokenType::MINUS, 0};
                case '*': return {TokenType::MUL, 0};
                case '/': return {TokenType::DIV, 0};
                case '(': return {TokenType::LPAREN, 0};
                case ')': return {TokenType::RPAREN, 0};
                default: throw std::runtime_error(std::string("Invalid char: ") + c);
            }
        }
        return {TokenType::END, 0};
    }

private:
    std::string text;
    size_t pos;

    Token number() {
        size_t start = pos;
        while (pos < text.size() && (isdigit(text[pos]) || text[pos] == '.')) {
            ++pos;
        }
        double val = std::stod(text.substr(start, pos - start));
        return {TokenType::NUMBER, val};
    }
};

// -------- Parser / Evaluator --------
class Parser {
public:
    explicit Parser(Lexer &lexer) : lexer(lexer) {
        currentToken = lexer.getNextToken();
    }

    double parse() { return expr(); }

private:
    Lexer &lexer;
    Token currentToken;

    void eat(TokenType type) {
        if (currentToken.type == type) {
            currentToken = lexer.getNextToken();
        } else {
            throw std::runtime_error("Unexpected token");
        }
    }

    // Expr → Term ((+|-) Term)*
    double expr() {
        double result = term();
        while (currentToken.type == TokenType::PLUS ||
               currentToken.type == TokenType::MINUS) {
            if (currentToken.type == TokenType::PLUS) {
                eat(TokenType::PLUS);
                result += term();
            } else {
                eat(TokenType::MINUS);
                result -= term();
            }
        }
        return result;
    }

    // Term → Factor ((*|/) Factor)*
    double term() {
        double result = factor();
        while (currentToken.type == TokenType::MUL ||
               currentToken.type == TokenType::DIV) {
            if (currentToken.type == TokenType::MUL) {
                eat(TokenType::MUL);
                result *= factor();
            } else {
                eat(TokenType::DIV);
                double denom = factor();
                if (denom == 0) throw std::runtime_error("Division by zero");
                result /= denom;
            }
        }
        return result;
    }

    // Factor → NUMBER | ( Expr )
    double factor() {
        if (currentToken.type == TokenType::NUMBER) {
            double val = currentToken.value;
            eat(TokenType::NUMBER);
            return val;
        } else if (currentToken.type == TokenType::LPAREN) {
            eat(TokenType::LPAREN);
            double val = expr();
            eat(TokenType::RPAREN);
            return val;
        } else if (currentToken.type == TokenType::MINUS) {
            // unary minus
            eat(TokenType::MINUS);
            return -factor();
        }
        throw std::runtime_error("Unexpected factor");
    }
};

// -------- Main Program --------
int main() {
    std::cout << "Mini Expression Compiler (type 'exit' to quit)\n";
    std::string line;
    while (true) {
        std::cout << ">> ";
        if (!std::getline(std::cin, line)) break;
        if (line == "exit") break;
        try {
            Lexer lexer(line);
            Parser parser(lexer);
            double result = parser.parse();
            std::cout << "Result = " << result << "\n";
        } catch (const std::exception &ex) {
            std::cerr << "Error: " << ex.what() << "\n";
        }
    }
    return 0;
}
