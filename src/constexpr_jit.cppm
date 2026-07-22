module;
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <variant>

export module constexpr_jit;

export namespace jit {
using NodeIndex = std::uint16_t;
inline constexpr NodeIndex NullNode = 0xFFFF;

struct Literal {
    double value;
};
struct Variable {
    std::string_view name;
};
struct BinaryOp {
    char op;
    NodeIndex left;
    NodeIndex right;
};
struct Call {
    std::string_view func_name;
    NodeIndex arg;
};

struct Node {
    std::variant<Literal, Variable, BinaryOp, Call> data;
};

struct AST {
    std::array<Node, 256> nodes{};
    NodeIndex root = NullNode;
    std::size_t size = 0;
};

enum class TokenType {
    Invalid,
    Let,
    Ident,
    Number,
    Plus,
    Minus,
    Star,
    Slash,
    Equal,
    OpenParen,
    CloseParen,
    Return,
    Eof
};

struct Token {
    TokenType type = TokenType::Invalid;
    std::string_view value;
};

struct Relocation {
    std::size_t offset;
    std::string_view symbol;
};

template <std::size_t CodeLimit = 512, std::size_t RelocLimit = 16>
struct CompiledBinary {
    std::array<std::uint8_t, CodeLimit> code{};
    std::array<Relocation, RelocLimit> relocations{};
    std::size_t code_size = 0;
    std::size_t relocation_count = 0;
};

enum class LexError { InvalidCharacter, MalformedNumber, BufferOverflow };

class Lexer {
  public:
    constexpr explicit Lexer(std::string_view source) : m_src(source) {}

    constexpr auto next_token() -> std::expected<Token, LexError> {
        skip_whitespace();
        if (m_pos >= m_src.size()) {
            return Token{TokenType::Eof, ""};
        }
        const char c = m_src[m_pos];
        if (c == '+') {
            m_pos++;
            return Token{TokenType::Plus, "+"};
        }
        if (c == '-') {
            m_pos++;
            return Token{TokenType::Minus, "-"};
        }
        if (c == '*') {
            m_pos++;
            return Token{TokenType::Star, "*"};
        }
        if (c == '/') {
            m_pos++;
            return Token{TokenType::Slash, "/"};
        }
        if (c == '=') {
            m_pos++;
            return Token{TokenType::Equal, "="};
        }
        if (c == '(') {
            m_pos++;
            return Token{TokenType::OpenParen, "("};
        }
        if (c == ')') {
            m_pos++;
            return Token{TokenType::CloseParen, ")"};
        }
        if (is_alpha(c)) {
            const std::size_t start = m_pos;
            while (m_pos < m_src.size() &&
                   (is_alpha(m_src[m_pos]) || is_digit(m_src[m_pos]))) {
                m_pos++;
            }
            const std::string_view val = m_src.substr(start, m_pos - start);
            if (val == "let") {
                return Token{TokenType::Let, val};
            }
            if (val == "return") {
                return Token{TokenType::Return, val};
            }
            return Token{TokenType::Ident, val};
        }
        if (is_digit(c) || c == '.') {
            const std::size_t start = m_pos;
            bool has_dot = (c == '.');
            m_pos++;
            while (m_pos < m_src.size() &&
                   (is_digit(m_src[m_pos]) || m_src[m_pos] == '.')) {
                if (m_src[m_pos] == '.') {
                    if (has_dot) {
                        return std::unexpected(LexError::MalformedNumber);
                    }
                    has_dot = true;
                }
                m_pos++;
            }
            const std::string_view val = m_src.substr(start, m_pos - start);
            if (val == ".") {
                return std::unexpected(LexError::InvalidCharacter);
            }
            return Token{TokenType::Number, val};
        }
        return std::unexpected(LexError::InvalidCharacter);
    }

  private:
    constexpr void skip_whitespace() {
        while (m_pos < m_src.size() && is_space(m_src[m_pos])) {
            m_pos++;
        }
    }

    static constexpr bool is_space(char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    }

    static constexpr bool is_alpha(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    }

    static constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }

    std::string_view m_src;
    std::size_t m_pos = 0;
};

template <std::size_t N> struct TokenList {
    std::array<Token, N> tokens{};
    std::size_t count = 0;
};

template <std::size_t MaxTokens = 64>
constexpr auto tokenize_all(std::string_view src)
    -> std::expected<TokenList<MaxTokens>, LexError> {
    Lexer lexer(src);
    TokenList<MaxTokens> list{};
    while (true) {
        auto tok_res = lexer.next_token();
        if (!tok_res) {
            return std::unexpected(tok_res.error());
        }
        auto tok = *tok_res;
        if (list.count >= MaxTokens) {
            return std::unexpected(LexError::BufferOverflow);
        }
        list.tokens[list.count++] = tok;
        if (tok.type == TokenType::Eof) {
            break;
        }
    }
    return list;
}

constexpr double constexpr_atof(std::string_view sv) {
    double val = 0.0;
    double frac = 0.0;
    double divisor = 1.0;
    bool has_dot = false;
    for (char c : sv) {
        if (c == '.') {
            has_dot = true;
            continue;
        }
        if (has_dot) {
            divisor *= 10.0;
            frac = frac * 10.0;
            frac += static_cast<double>(c - '0');
        } else {
            val = val * 10.0;
            val += static_cast<double>(c - '0');
        }
    }
    return val + (frac / divisor);
}

class Parser {
  public:
    constexpr explicit Parser(std::span<const Token> tokens)
        : m_tokens(tokens) {}

    constexpr std::expected<AST, LexError> parse() {
        AST ast{};
        auto res = parse_expr(ast, 0);
        if (!res) {
            return std::unexpected(res.error());
        }
        ast.root = *res;
        return ast;
    }

  private:
    constexpr Token peek() const {
        if (m_pos < m_tokens.size()) {
            return m_tokens[m_pos];
        }
        return Token{TokenType::Eof, ""};
    }

    constexpr Token consume() {
        if (m_pos < m_tokens.size()) {
            return m_tokens[m_pos++];
        }
        return Token{TokenType::Eof, ""};
    }

    // precedence climbing
    constexpr std::expected<NodeIndex, LexError> parse_expr(AST &ast,
                                                            int min_prec) {
        auto lhs = parse_primary(ast);
        if (!lhs) {
            return lhs;
        }
        while (is_binary_op(peek().type) && get_prec(peek().type) >= min_prec) {
            Token op_tok = consume();
            char op_char = op_tok.value.empty() ? '?' : op_tok.value[0];
            int prec = get_prec(op_tok.type);
            auto rhs = parse_expr(ast, prec + 1);
            if (!rhs) {
                return rhs;
            }
            if (ast.size >= ast.nodes.size()) {
                return std::unexpected(LexError::BufferOverflow);
            }
            NodeIndex node_idx = static_cast<NodeIndex>(ast.size++);
            ast.nodes[node_idx] = Node{BinaryOp{op_char, *lhs, *rhs}};
            lhs = node_idx;
        }
        return lhs;
    }

    constexpr std::expected<NodeIndex, LexError> parse_primary(AST &ast) {
        Token t = consume();
        if (t.type == TokenType::Number) {
            if (ast.size >= ast.nodes.size()) {
                return std::unexpected(LexError::BufferOverflow);
            }
            NodeIndex idx = static_cast<NodeIndex>(ast.size++);
            ast.nodes[idx] = Node{Literal{constexpr_atof(t.value)}};
            return idx;
        }
        if (t.type == TokenType::Ident) {
            if (peek().type == TokenType::OpenParen) {
                consume();
                auto arg = parse_expr(ast, 0);
                if (!arg) {
                    return arg;
                }
                if (peek().type == TokenType::CloseParen) {
                    consume();
                } else {
                    return std::unexpected(LexError::InvalidCharacter);
                }
                if (ast.size >= ast.nodes.size()) {
                    return std::unexpected(LexError::BufferOverflow);
                }
                NodeIndex idx = static_cast<NodeIndex>(ast.size++);
                ast.nodes[idx] = Node{Call{t.value, *arg}};
                return idx;
            }
            if (ast.size >= ast.nodes.size()) {
                return std::unexpected(LexError::BufferOverflow);
            }
            NodeIndex idx = static_cast<NodeIndex>(ast.size++);
            ast.nodes[idx] = Node{Variable{t.value}};
            return idx;
        }

        if (t.type == TokenType::OpenParen) {
            auto expr = parse_expr(ast, 0);
            if (!expr) {
                return expr;
            }
            if (peek().type == TokenType::CloseParen) {
                consume();
                return expr;
            }
            return std::unexpected(LexError::InvalidCharacter);
        }

        return std::unexpected(LexError::InvalidCharacter);
    }

    static constexpr int get_prec(TokenType t) {
        if (t == TokenType::Plus || t == TokenType::Minus) {
            return 1;
        }
        if (t == TokenType::Star || t == TokenType::Slash) {
            return 2;
        }
        return 0;
    }

    static constexpr bool is_binary_op(TokenType t) {
        return t == TokenType::Plus || t == TokenType::Minus ||
               t == TokenType::Star || t == TokenType::Slash;
    }

    std::span<const Token> m_tokens;
    std::size_t m_pos = 0;
};
} // namespace jit

namespace {
constexpr bool test_lexing_valid_program() {
    std::string_view code = "let x = 3.14 return sin(x)";
    auto result = jit::tokenize_all<10>(code);
    if (!result) {
        return false;
    }

    const auto &list = *result;
    if (list.count != 10) {
        return false;
    }

    return list.tokens[0].type == jit::TokenType::Let &&
           list.tokens[1].type == jit::TokenType::Ident &&
           list.tokens[1].value == "x" &&
           list.tokens[2].type == jit::TokenType::Equal &&
           list.tokens[3].type == jit::TokenType::Number &&
           list.tokens[3].value == "3.14" &&
           list.tokens[4].type == jit::TokenType::Return &&
           list.tokens[5].type == jit::TokenType::Ident &&
           list.tokens[5].value == "sin" &&
           list.tokens[6].type == jit::TokenType::OpenParen &&
           list.tokens[7].type == jit::TokenType::Ident &&
           list.tokens[7].value == "x" &&
           list.tokens[8].type == jit::TokenType::CloseParen &&
           list.tokens[9].type == jit::TokenType::Eof;
}

constexpr bool test_parsing_math() {
    std::array<jit::Token, 6> tokens = {jit::Token{jit::TokenType::Number, "3"},
                                        jit::Token{jit::TokenType::Plus, "+"},
                                        jit::Token{jit::TokenType::Number, "4"},
                                        jit::Token{jit::TokenType::Star, "*"},
                                        jit::Token{jit::TokenType::Number, "2"},
                                        jit::Token{jit::TokenType::Eof, ""}};

    jit::Parser parser(tokens);
    auto ast_res = parser.parse();
    if (!ast_res) {
        return false;
    }

    auto &root = ast_res->nodes[ast_res->root];
    if (!std::holds_alternative<jit::BinaryOp>(root.data)) {
        return false;
    }

    auto bop = std::get<jit::BinaryOp>(root.data);
    return bop.op == '+';
}

static_assert(test_lexing_valid_program(),
              "Lexer failed to tokenize valid input program");
static_assert(test_parsing_math(),
              "Parser failed to correctly structure expression");
} // namespace