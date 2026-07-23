module;
#include <array>
#include <bit>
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

enum class LexError {
    InvalidCharacter,
    MalformedNumber,
    BufferOverflow,
    SyntaxError,
    SymbolNotFound,
    CodeGenError
};

struct SymbolBinding {
    std::string_view name;
    NodeIndex node_idx = NullNode;
};

struct SymbolTable {
    std::array<SymbolBinding, 16> bindings{};
    std::size_t count = 0;

    constexpr void set(std::string_view name, NodeIndex idx) {
        for (std::size_t i = 0; i < count; ++i) {
            if (bindings[i].name == name) {
                bindings[i].node_idx = idx;
                return;
            }
        }
        if (count < bindings.size()) {
            bindings[count++] = SymbolBinding{name, idx};
        }
    }

    [[nodiscard]] constexpr std::expected<NodeIndex, LexError>
    get(std::string_view name) const {
        for (std::size_t i = 0; i < count; ++i) {
            if (bindings[i].name == name) {
                return bindings[i].node_idx;
            }
        }
        return std::unexpected(LexError::SymbolNotFound);
    }
};

class Lexer {
  public:
    constexpr explicit Lexer(std::string_view source) : m_src(source) {}

    constexpr std::expected<Token, LexError> next_token() {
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

template <std::size_t MaxTokens = 128>
constexpr std::expected<TokenList<MaxTokens>, LexError>
tokenize_all(std::string_view src) {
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
            frac = frac * 10.0 + static_cast<double>(c - '0');
        } else {
            val = val * 10.0 + static_cast<double>(c - '0');
        }
    }
    return val + (frac / divisor);
}

class Parser {
  public:
    constexpr explicit Parser(std::span<const Token> tokens)
        : m_tokens(tokens) {}

    constexpr std::expected<std::pair<AST, SymbolTable>, LexError>
    parse_program() {
        AST ast{};
        SymbolTable symbols{};
        while (peek().type != TokenType::Eof) {
            if (peek().type == TokenType::Let) {
                consume();
                Token var_tok = consume();
                if (var_tok.type != TokenType::Ident) {
                    return std::unexpected(LexError::SyntaxError);
                }
                if (consume().type != TokenType::Equal) {
                    return std::unexpected(LexError::SyntaxError);
                }
                auto expr_idx = parse_expr(ast, 0);
                if (!expr_idx) {
                    return std::unexpected(expr_idx.error());
                }
                symbols.set(var_tok.value, *expr_idx);
            } else if (peek().type == TokenType::Return) {
                consume();
                auto expr_idx = parse_expr(ast, 0);
                if (!expr_idx) {
                    return std::unexpected(expr_idx.error());
                }
                ast.root = *expr_idx;
                return std::pair{ast, symbols};
            } else {
                return std::unexpected(LexError::SyntaxError);
            }
        }
        return std::unexpected(LexError::SyntaxError);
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
                if (peek().type != TokenType::CloseParen) {
                    return std::unexpected(LexError::SyntaxError);
                }
                consume();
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
            if (peek().type != TokenType::CloseParen) {
                return std::unexpected(LexError::SyntaxError);
            }
            consume();
            return expr;
        }
        return std::unexpected(LexError::SyntaxError);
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

template <std::size_t CodeLimit = 512, std::size_t RelocLimit = 16>
class CodeGenerator {
  public:
    constexpr explicit CodeGenerator(const AST &ast, const SymbolTable &symbols)
        : m_ast(ast), m_symbols(symbols) {}

    constexpr std::expected<CompiledBinary<CodeLimit, RelocLimit>, LexError>
    generate() {
        // push rbp
        emit_byte(0x55);
        // mov rbp, rsp
        emit_byte(0x48);
        emit_byte(0x89);
        emit_byte(0xE5);
        // sub rsp, 64
        emit_byte(0x48);
        emit_byte(0x83);
        emit_byte(0xEC);
        emit_byte(0x40);
        auto res = generate_node(m_ast.root, 0);
        if (!res) {
            return std::unexpected(res.error());
        }
        // add rsp, 64
        emit_byte(0x48);
        emit_byte(0x83);
        emit_byte(0xC4);
        emit_byte(0x40);
        // pop rbp
        emit_byte(0x5D);
        // ret
        emit_byte(0xC3);
        return m_bin;
    }

  private:
    constexpr std::expected<void, LexError>
    generate_node(NodeIndex idx, std::uint8_t target_reg) {
        if (idx == NullNode || idx >= m_ast.size) {
            return std::unexpected(LexError::CodeGenError);
        }
        const auto &node = m_ast.nodes[idx];
        if (std::holds_alternative<Literal>(node.data)) {
            double val = std::get<Literal>(node.data).value;
            std::uint64_t raw_bits = std::bit_cast<std::uint64_t>(val);
            // mov rax, imm64
            emit_byte(0x48);
            emit_byte(0xB8);
            emit_uint64(raw_bits);
            // movq xmmN, rax
            emit_byte(0x66);
            emit_byte(0x48);
            emit_byte(0x0F);
            emit_byte(0x6E);
            emit_byte(static_cast<std::uint8_t>(0xC0 + target_reg * 8));
            return {};
        }
        if (std::holds_alternative<Variable>(node.data)) {
            std::string_view name = std::get<Variable>(node.data).name;
            auto bound_idx = m_symbols.get(name);
            if (!bound_idx) {
                return std::unexpected(bound_idx.error());
            }
            return generate_node(*bound_idx, target_reg);
        }
        if (std::holds_alternative<BinaryOp>(node.data)) {
            const auto &bop = std::get<BinaryOp>(node.data);
            std::uint8_t left_reg = target_reg;
            std::uint8_t right_reg = target_reg + 1;
            if (right_reg >= 8) {
                return std::unexpected(LexError::CodeGenError);
            }
            auto l_res = generate_node(bop.left, left_reg);
            if (!l_res) {
                return l_res;
            }
            auto r_res = generate_node(bop.right, right_reg);
            if (!r_res) {
                return r_res;
            }
            std::uint8_t op_code = 0x58; // addsd
            if (bop.op == '-') {
                op_code = 0x5C; // subsd
            }
            if (bop.op == '*') {
                op_code = 0x59; // mulsd
            }
            if (bop.op == '/') {
                op_code = 0x5E; // divsd
            }
            // <op>sd xmmD, xmmS
            emit_byte(0xF2);
            emit_byte(0x0F);
            emit_byte(op_code);
            emit_byte(
                static_cast<std::uint8_t>(0xC0 + left_reg * 8 + right_reg));
            return {};
        }
        if (std::holds_alternative<Call>(node.data)) {
            const auto &call = std::get<Call>(node.data);
            for (std::uint8_t r = 0; r < target_reg; ++r) {
                // movsd [rbp - 16*(r+1)], xmm_r
                emit_byte(0xF2);
                emit_byte(0x0F);
                emit_byte(0x11);
                emit_byte(static_cast<std::uint8_t>(0x45 + r * 8));
                emit_byte(static_cast<std::uint8_t>(-16 * (r + 1)));
            }
            auto arg_res = generate_node(call.arg, 0);
            if (!arg_res) {
                return arg_res;
            }
            if (m_bin.relocation_count >= m_bin.relocations.size()) {
                return std::unexpected(LexError::BufferOverflow);
            }
            std::size_t patch_offset = m_bin.code_size + 2;
            m_bin.relocations[m_bin.relocation_count++] =
                Relocation{patch_offset, call.func_name};
            // mov rax, 0x0000000000000000
            emit_byte(0x48);
            emit_byte(0xB8);
            emit_uint64(0x0);
            // call rax
            emit_byte(0xFF);
            emit_byte(0xD0);
            if (target_reg != 0) {
                // movsd xmmTarget, xmm0
                emit_byte(0xF2);
                emit_byte(0x0F);
                emit_byte(0x10);
                emit_byte(static_cast<std::uint8_t>(0xC0 + target_reg * 8));
            }
            for (std::uint8_t r = 0; r < target_reg; ++r) {
                // movsd xmm_r, [rbp - 16*(r+1)]
                emit_byte(0xF2);
                emit_byte(0x0F);
                emit_byte(0x10);
                emit_byte(static_cast<std::uint8_t>(0x45 + r * 8));
                emit_byte(static_cast<std::uint8_t>(-16 * (r + 1)));
            }
            return {};
        }
        return std::unexpected(LexError::CodeGenError);
    }

    constexpr void emit_byte(std::uint8_t b) {
        if (m_bin.code_size < m_bin.code.size()) {
            m_bin.code[m_bin.code_size++] = b;
        }
    }

    constexpr void emit_uint64(std::uint64_t val) {
        for (int i = 0; i < 8; ++i) {
            emit_byte(static_cast<std::uint8_t>(val & 0xFF));
            val >>= 8;
        }
    }

    const AST &m_ast;
    const SymbolTable &m_symbols;
    CompiledBinary<CodeLimit, RelocLimit> m_bin{};
};

template <std::size_t CodeLimit = 512>
constexpr std::expected<CompiledBinary<CodeLimit>, LexError>
compile(std::string_view source) {
    auto tokens_res = tokenize_all<128>(source);
    if (!tokens_res) {
        return std::unexpected(tokens_res.error());
    }
    Parser parser(
        std::span<const Token>(tokens_res->tokens.data(), tokens_res->count));
    auto parse_res = parser.parse_program();
    if (!parse_res) {
        return std::unexpected(parse_res.error());
    }
    CodeGenerator<CodeLimit> codegen(parse_res->first, parse_res->second);
    return codegen.generate();
}
} // namespace jit