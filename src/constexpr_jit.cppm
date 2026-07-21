module;
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <string_view>
#include <variant>

export module constexpr_jit;

export namespace jit {

// =========================================================================
// Core Data Structures
// =========================================================================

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

// =========================================================================
// Error Handling
// =========================================================================

enum class LexError { InvalidCharacter, MalformedNumber, BufferOverflow };

// =========================================================================
// Compile-Time Lexer / Tokenizer
// =========================================================================

class Lexer {
  public:
    constexpr explicit Lexer(std::string_view source) : m_src(source) {}

    constexpr auto next_token() -> std::expected<Token, LexError> {
        skip_whitespace();
        if (m_pos >= m_src.size()) {
            return Token{TokenType::Eof, ""};
        }

        const char c = m_src[m_pos];

        // 1. Single character operators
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

        // 2. Identifiers & Keywords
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

        // 3. Numbers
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

// =========================================================================
// Compile-Time Helper Collection
// =========================================================================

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
} // namespace jit

// =============================================================================
// Compile-Time Verification Suite (The static_assert tests)
// =============================================================================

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

constexpr bool test_lexing_malformed_number() {
    std::string_view code = "let x = 3.14.15";
    auto result = jit::tokenize_all<10>(code);
    return !result && result.error() == jit::LexError::MalformedNumber;
}

constexpr bool test_lexing_invalid_char() {
    std::string_view code = "let x = 3 @";
    auto result = jit::tokenize_all<10>(code);
    return !result && result.error() == jit::LexError::InvalidCharacter;
}

// These assertions run directly during compilation!
static_assert(test_lexing_valid_program(),
              "Lexer failed to tokenize valid input program");
static_assert(test_lexing_malformed_number(),
              "Lexer failed to detect multiple decimal points");
static_assert(test_lexing_invalid_char(),
              "Lexer failed to identify unexpected characters");
} // namespace