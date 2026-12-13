#include "calc.hpp"

#include <cassert>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// Longest expression the keys will build. Keeps the display readable and the parser's
// recursion shallow.
constexpr size_t MAX_EXPRESSION_LEN = 200;
constexpr int MAX_NESTING = 256;
constexpr int SIGNIFICANT_DIGITS = 15;
constexpr double PI_VALUE = 3.14159265358979323846;
constexpr double E_VALUE = 2.71828182845904523536;
constexpr double DEGREES_PER_TURN = 360.0;
constexpr double DEGREES_PER_QUARTER = 90.0;
constexpr double RADIANS_PER_DEGREE = PI_VALUE / 180.0;
constexpr double PERCENT_DIVISOR = 100.0;
// A sum, difference or trig result smaller than this fraction of its inputs is rounding noise
// (0.1 + 0.2 - 0.3 gives 5.55e-17; sin(pi) gives 1.22e-16) and is shown as 0.
constexpr double NOISE_FRACTION = 1e-14;

enum class CalcFunction
{
    SIN,
    COS,
    TAN,
    LN,
    LOG,
    SQRT,
};

struct FunctionName
{
    const char* name;
    CalcFunction function;
    CalcKey key;
};

struct ConstantName
{
    const char* name;
    double value;
    CalcKey key;
};

enum class TokenType
{
    NUMBER,
    PLUS,
    MINUS,
    STAR,
    SLASH,
    CARET,
    PERCENT,
    OPEN,
    CLOSE,
    FUNCTION,
    END,
};

struct Token
{
    TokenType type = TokenType::END;
    double number = 0.0;
    CalcFunction function = CalcFunction::SIN;
};

struct CharToken
{
    char c;
    TokenType type;
};

struct CharKey
{
    char c;
    CalcKey key;
};

struct PasteWord
{
    const char* text;
    CalcKey key;
};

struct TextReplacement
{
    const char* from;
    const char* to;
};

struct Parser
{
    std::vector<Token> tokens;
    size_t index = 0;
    int nesting = 0;
    AngleUnit angle_unit = AngleUnit::DEGREES;
    CalcError error = CalcError::NONE;
};

// Longest names first, so "sqrt" isn't read as something shorter.
static constexpr FunctionName FUNCTIONS[] = {
    { "sqrt", CalcFunction::SQRT, CalcKey::SQRT }, { "sin", CalcFunction::SIN, CalcKey::SIN },
    { "cos", CalcFunction::COS, CalcKey::COS },    { "tan", CalcFunction::TAN, CalcKey::TAN },
    { "log", CalcFunction::LOG, CalcKey::LOG },    { "ln", CalcFunction::LN, CalcKey::LN },
};

static constexpr ConstantName CONSTANTS[] = {
    { "pi", PI_VALUE, CalcKey::PI },
    { "e", E_VALUE, CalcKey::E },
};

static constexpr CharToken CHAR_TOKENS[] = {
    { '+', TokenType::PLUS },  { '-', TokenType::MINUS }, { '*', TokenType::STAR },
    { '/', TokenType::SLASH }, { '^', TokenType::CARET }, { '%', TokenType::PERCENT },
    { '(', TokenType::OPEN },  { ')', TokenType::CLOSE },
};

static constexpr CharKey CHAR_KEYS[] = {
    { '.', CalcKey::POINT },       { ',', CalcKey::POINT },    { '+', CalcKey::ADD },
    { '-', CalcKey::SUBTRACT },    { '*', CalcKey::MULTIPLY }, { '/', CalcKey::DIVIDE },
    { '^', CalcKey::POWER },       { '%', CalcKey::PERCENT },  { '(', CalcKey::OPEN_PAREN },
    { ')', CalcKey::CLOSE_PAREN }, { '=', CalcKey::EQUALS },
};

// Words pasted text may contain, besides single characters. Longest first.
static constexpr PasteWord PASTE_WORDS[] = {
    { "sqrt", CalcKey::SQRT },  { "√", CalcKey::SQRT },   { "sin", CalcKey::SIN },
    { "cos", CalcKey::COS },    { "tan", CalcKey::TAN },  { "log", CalcKey::LOG },
    { "ln", CalcKey::LN },      { "pi", CalcKey::PI },    { "π", CalcKey::PI },
    { "×", CalcKey::MULTIPLY }, { "÷", CalcKey::DIVIDE }, { "−", CalcKey::SUBTRACT },
    { "e", CalcKey::E },
};

static constexpr TextReplacement DISPLAY_REPLACEMENTS[] = {
    { "sqrt", "√" }, { "pi", "π" }, { "*", "×" }, { "/", "÷" }, { "-", "−" },
};

// Exact sin and cos at 0°, 90°, 180°, 270°.
static constexpr double QUARTER_SIN[] = { 0.0, 1.0, 0.0, -1.0 };
static constexpr double QUARTER_COS[] = { 1.0, 0.0, -1.0, 0.0 };

static bool starts_new_expression(CalcKey key);
static void append(std::string& text, const char* part);
static void insert_digit(std::string& text, char digit);
static void insert_point(std::string& text);
static void insert_operator(std::string& text, char op);
static void insert_minus(std::string& text);
static void insert_percent(std::string& text);
static void insert_close_paren(std::string& text);
static void negate(std::string& text);
static void backspace(std::string& text);
static void evaluate(Calc& calc);
static bool is_digit(char c);
static bool is_binary_operator(char c);
static bool ends_with_operand(const std::string& text);
static bool ends_with(const std::string& text, size_t end, const char* suffix);
static int count_char(const std::string& text, char c);
static size_t number_start(const std::string& text, size_t end);
static bool operand_start(const std::string& text, size_t& start);
static bool starts_with_word(const std::string& text, size_t pos, const char* word);
static bool exponent_follows(const std::string& text, size_t pos);
static bool tokenize(const std::string& text, std::vector<Token>& tokens);
static bool read_number(const std::string& text, size_t start, double& value, size_t& len);
static const Token& peek(const Parser& parser);
static bool fail(Parser& parser, CalcError error);
static bool check_value(Parser& parser, double value);
static bool parse_sum(Parser& parser, double& value);
static bool parse_product(Parser& parser, double& value);
static bool parse_unary(Parser& parser, double& value);
static bool parse_power(Parser& parser, double& value);
static bool parse_postfix(Parser& parser, double& value);
static bool parse_primary(Parser& parser, double& value);
static bool parse_group(Parser& parser, double& value);
static bool starts_operand(TokenType type);
static bool apply_function(Parser& parser, CalcFunction function, double argument, double& value);
static bool apply_trig(Parser& parser, CalcFunction function, double argument, double& value);

void calc_press(Calc& calc, CalcKey key)
{
    std::string& text = calc.expression;
    bool was_result = calc.showing_result;
    calc.error = CalcError::NONE;

    if (key == CalcKey::ANGLE_UNIT)
    {
        calc.angle_unit =
            calc.angle_unit == AngleUnit::DEGREES ? AngleUnit::RADIANS : AngleUnit::DEGREES;
        return;
    }

    if (key == CalcKey::EQUALS && was_result)
    {
        return;
    }

    calc.showing_result = false;
    if (was_result && starts_new_expression(key))
    {
        text.clear();
    }

    // Continuing a negative result with ^ means the whole result: (-5)^2, not -(5^2).
    if (was_result && key == CalcKey::POWER && !text.empty() && text[0] == '-')
    {
        text = "(" + text + ")";
    }

    switch (key)
    {
        case CalcKey::DIGIT_0:
        case CalcKey::DIGIT_1:
        case CalcKey::DIGIT_2:
        case CalcKey::DIGIT_3:
        case CalcKey::DIGIT_4:
        case CalcKey::DIGIT_5:
        case CalcKey::DIGIT_6:
        case CalcKey::DIGIT_7:
        case CalcKey::DIGIT_8:
        case CalcKey::DIGIT_9:
            insert_digit(text, (char)('0' + ((int)key - (int)CalcKey::DIGIT_0)));
            break;

        case CalcKey::POINT:
            insert_point(text);
            break;

        case CalcKey::ADD:
            insert_operator(text, '+');
            break;

        case CalcKey::SUBTRACT:
            insert_minus(text);
            break;

        case CalcKey::MULTIPLY:
            insert_operator(text, '*');
            break;

        case CalcKey::DIVIDE:
            insert_operator(text, '/');
            break;

        case CalcKey::POWER:
            insert_operator(text, '^');
            break;

        case CalcKey::PERCENT:
            insert_percent(text);
            break;

        case CalcKey::OPEN_PAREN:
            append(text, "(");
            break;

        case CalcKey::CLOSE_PAREN:
            insert_close_paren(text);
            break;

        case CalcKey::SIN:
        case CalcKey::COS:
        case CalcKey::TAN:
        case CalcKey::LN:
        case CalcKey::LOG:
        case CalcKey::SQRT:
            for (const FunctionName& function : FUNCTIONS)
            {
                if (function.key == key)
                {
                    std::string part = std::string(function.name) + "(";
                    append(text, part.c_str());
                }
            }
            break;

        case CalcKey::PI:
            append(text, "pi");
            break;

        case CalcKey::E:
            append(text, "e");
            break;

        case CalcKey::NEGATE:
            negate(text);
            break;

        case CalcKey::CLEAR:
            text.clear();
            calc.previous.clear();
            break;

        case CalcKey::BACKSPACE:
            backspace(text);
            break;

        case CalcKey::EQUALS:
            evaluate(calc);
            break;

        case CalcKey::ANGLE_UNIT:
            // Handled above: it changes no text.
            break;
    }
}

bool calc_type_char(Calc& calc, uint32_t codepoint)
{
    if (codepoint >= '0' && codepoint <= '9')
    {
        calc_press(calc, (CalcKey)((int)CalcKey::DIGIT_0 + (int)(codepoint - '0')));
        return true;
    }

    for (const CharKey& char_key : CHAR_KEYS)
    {
        if ((uint32_t)(unsigned char)char_key.c == codepoint)
        {
            calc_press(calc, char_key.key);
            return true;
        }
    }

    return false;
}

void calc_paste(Calc& calc, const std::string& text)
{
    size_t i = 0;
    while (i < text.size())
    {
        char c = text[i];

        // An exponent right after a number: 1.5e20, 2E-3.
        bool after_number = i > 0 && (is_digit(text[i - 1]) || text[i - 1] == '.');
        if ((c == 'e' || c == 'E') && after_number && exponent_follows(text, i + 1) &&
            !calc.expression.empty() && is_digit(calc.expression.back()))
        {
            append(calc.expression, "E");
            i++;
            continue;
        }

        bool matched = false;
        for (const PasteWord& word : PASTE_WORDS)
        {
            if (!starts_with_word(text, i, word.text))
            {
                continue;
            }

            CalcKey key = word.key;
            calc_press(calc, key);
            i += strlen(word.text);
            matched = true;

            // The key already opened the function's parenthesis: skip the pasted one.
            bool is_function = false;
            for (const FunctionName& function : FUNCTIONS)
            {
                if (function.key == key)
                {
                    is_function = true;
                }
            }
            if (is_function)
            {
                while (i < text.size() && text[i] == ' ')
                {
                    i++;
                }
                if (i < text.size() && text[i] == '(')
                {
                    i++;
                }
            }
            break;
        }
        if (matched)
        {
            continue;
        }

        // Pasting never evaluates, and ',' is a thousands separator in pasted numbers.
        if (c != '=' && c != ',')
        {
            calc_type_char(calc, (uint32_t)(unsigned char)c);
        }
        i++;
    }
}

CalcError calc_evaluate(const std::string& expression, AngleUnit angle_unit, double& value)
{
    Parser parser;
    parser.angle_unit = angle_unit;
    if (expression.size() > MAX_EXPRESSION_LEN * 2 || !tokenize(expression, parser.tokens))
    {
        return CalcError::SYNTAX;
    }

    double result = 0.0;
    if (!parse_sum(parser, result))
    {
        return parser.error;
    }

    // Leftover tokens, such as an extra ')'.
    if (peek(parser).type != TokenType::END)
    {
        return CalcError::SYNTAX;
    }

    value = result;
    return CalcError::NONE;
}

void calc_format_number(double value, std::string& text)
{
    assert(std::isfinite(value));

    // -0.0 == 0.0, so this turns -0 into 0.
    if (value == 0.0)
    {
        value = 0.0;
    }

    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%.*g", SIGNIFICANT_DIGITS, value);

    // printf writes 1.5e+20 and 1e-05; we show 1.5E20 and 1E-5.
    const char* exponent = strchr(buffer, 'e');
    if (exponent == nullptr)
    {
        text = buffer;
        return;
    }

    text.assign(buffer, (size_t)(exponent - buffer));
    text.push_back('E');

    const char* digits = exponent + 1;
    if (*digits == '-')
    {
        text.push_back('-');
        digits++;
    }
    else if (*digits == '+')
    {
        digits++;
    }

    while (digits[0] == '0' && digits[1] != '\0')
    {
        digits++;
    }
    text += digits;
}

void calc_display_text(const std::string& expression, std::string& text)
{
    text.clear();
    size_t i = 0;
    while (i < expression.size())
    {
        bool replaced = false;
        for (const TextReplacement& replacement : DISPLAY_REPLACEMENTS)
        {
            size_t len = strlen(replacement.from);
            if (expression.compare(i, len, replacement.from) == 0)
            {
                text += replacement.to;
                i += len;
                replaced = true;
                break;
            }
        }

        if (!replaced)
        {
            text.push_back(expression[i]);
            i++;
        }
    }
}

static bool starts_new_expression(CalcKey key)
{
    switch (key)
    {
        case CalcKey::DIGIT_0:
        case CalcKey::DIGIT_1:
        case CalcKey::DIGIT_2:
        case CalcKey::DIGIT_3:
        case CalcKey::DIGIT_4:
        case CalcKey::DIGIT_5:
        case CalcKey::DIGIT_6:
        case CalcKey::DIGIT_7:
        case CalcKey::DIGIT_8:
        case CalcKey::DIGIT_9:
        case CalcKey::POINT:
        case CalcKey::OPEN_PAREN:
        case CalcKey::SIN:
        case CalcKey::COS:
        case CalcKey::TAN:
        case CalcKey::LN:
        case CalcKey::LOG:
        case CalcKey::SQRT:
        case CalcKey::PI:
        case CalcKey::E:
            return true;

        case CalcKey::ADD:
        case CalcKey::SUBTRACT:
        case CalcKey::MULTIPLY:
        case CalcKey::DIVIDE:
        case CalcKey::POWER:
        case CalcKey::PERCENT:
        case CalcKey::CLOSE_PAREN:
        case CalcKey::NEGATE:
        case CalcKey::CLEAR:
        case CalcKey::BACKSPACE:
        case CalcKey::EQUALS:
        case CalcKey::ANGLE_UNIT:
            return false;
    }

    return false;
}

static void append(std::string& text, const char* part)
{
    if (text.size() + strlen(part) > MAX_EXPRESSION_LEN)
    {
        return;
    }

    text += part;
}

static void insert_digit(std::string& text, char digit)
{
    // A lone 0 is replaced, so typing 0 then 5 gives 5, not 05.
    size_t start = number_start(text, text.size());
    if (text.size() - start == 1 && text[start] == '0')
    {
        text.back() = digit;
        return;
    }

    char part[2] = { digit, '\0' };
    append(text, part);
}

static void insert_point(std::string& text)
{
    size_t start = number_start(text, text.size());
    for (size_t i = start; i < text.size(); i++)
    {
        if (text[i] == '.' || text[i] == 'E')
        {
            return;
        }
    }

    if (start == text.size())
    {
        append(text, "0.");
        return;
    }

    append(text, ".");
}

static void insert_operator(std::string& text, char op)
{
    // A new operator replaces the one before it: "2+" then "×" gives "2×".
    while (!text.empty() && is_binary_operator(text.back()))
    {
        text.pop_back();
    }

    if (text.empty() || text.back() == '(')
    {
        return;
    }

    char part[2] = { op, '\0' };
    append(text, part);
}

static void insert_minus(std::string& text)
{
    // After × ÷ ^ or ( a minus is a sign: "2×-3". After + or - it replaces them.
    if (!text.empty() && (text.back() == '+' || text.back() == '-'))
    {
        text.pop_back();
    }

    append(text, "-");
}

static void insert_percent(std::string& text)
{
    if (ends_with_operand(text))
    {
        append(text, "%");
    }
}

static void insert_close_paren(std::string& text)
{
    if (count_char(text, '(') > count_char(text, ')') && ends_with_operand(text))
    {
        append(text, ")");
    }
}

static void negate(std::string& text)
{
    size_t start = 0;
    if (!operand_start(text, start))
    {
        insert_minus(text);
        return;
    }

    // Already negative: remove the sign.
    bool has_sign = start > 0 && text[start - 1] == '-';
    bool sign_is_unary =
        has_sign && (start == 1 || is_binary_operator(text[start - 2]) || text[start - 2] == '(');
    if (sign_is_unary)
    {
        text.erase(start - 1, 1);
        return;
    }

    // Right after another operand ("2(3)") a bare minus would turn into subtraction.
    bool after_operand = start > 0 && ends_with_operand(text.substr(0, start));
    text.insert(start, after_operand ? "*-" : "-");
}

static void backspace(std::string& text)
{
    if (text.empty())
    {
        return;
    }

    for (const FunctionName& function : FUNCTIONS)
    {
        std::string name = std::string(function.name) + "(";
        if (ends_with(text, text.size(), name.c_str()))
        {
            text.erase(text.size() - name.size());
            return;
        }
    }

    if (ends_with(text, text.size(), "pi"))
    {
        text.erase(text.size() - 2);
        return;
    }

    text.pop_back();
}

static void evaluate(Calc& calc)
{
    std::string& text = calc.expression;
    if (text.empty())
    {
        return;
    }

    int missing = count_char(text, '(') - count_char(text, ')');
    for (int i = 0; i < missing; i++)
    {
        text.push_back(')');
    }

    double value = 0.0;
    CalcError error = calc_evaluate(text, calc.angle_unit, value);
    calc.previous = text;
    if (error != CalcError::NONE)
    {
        calc.error = error;
        return;
    }

    calc_format_number(value, text);
    calc.showing_result = true;
}

static bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool is_binary_operator(char c)
{
    return c == '+' || c == '-' || c == '*' || c == '/' || c == '^';
}

static bool ends_with_operand(const std::string& text)
{
    if (text.empty())
    {
        return false;
    }

    // Digits, a closed group, a percent, or a constant ("pi" ends in i, "e" is e).
    char last = text.back();
    return is_digit(last) || last == '.' || last == ')' || last == '%' || last == 'i' ||
           last == 'e';
}

static bool ends_with(const std::string& text, size_t end, const char* suffix)
{
    size_t len = strlen(suffix);
    return end >= len && text.compare(end - len, len, suffix) == 0;
}

static int count_char(const std::string& text, char c)
{
    int count = 0;
    for (char t : text)
    {
        if (t == c)
        {
            count++;
        }
    }
    return count;
}

static size_t number_start(const std::string& text, size_t end)
{
    size_t i = end;
    while (i > 0 && (is_digit(text[i - 1]) || text[i - 1] == '.' || text[i - 1] == 'E'))
    {
        i--;
    }

    // A signed exponent: back over "E-" or "E+" and the digits before it.
    if (i >= 2 && (text[i - 1] == '-' || text[i - 1] == '+') && text[i - 2] == 'E')
    {
        i -= 2;
        while (i > 0 && (is_digit(text[i - 1]) || text[i - 1] == '.'))
        {
            i--;
        }
    }

    return i;
}

static bool operand_start(const std::string& text, size_t& start)
{
    size_t end = text.size();
    while (end > 0 && text[end - 1] == '%')
    {
        end--;
    }
    if (end == 0)
    {
        return false;
    }

    char last = text[end - 1];
    if (is_digit(last) || last == '.')
    {
        start = number_start(text, end);
        return true;
    }

    if (ends_with(text, end, "pi"))
    {
        start = end - 2;
        return true;
    }

    if (last == 'e')
    {
        start = end - 1;
        return true;
    }

    if (last != ')')
    {
        return false;
    }

    // Back to the matching '(' and the function name before it, if any.
    int depth = 0;
    size_t i = end;
    while (i > 0)
    {
        i--;
        if (text[i] == ')')
        {
            depth++;
        }
        else if (text[i] == '(')
        {
            depth--;
            if (depth == 0)
            {
                break;
            }
        }
    }
    if (depth != 0)
    {
        return false;
    }

    start = i;
    for (const FunctionName& function : FUNCTIONS)
    {
        if (ends_with(text, i, function.name))
        {
            start = i - strlen(function.name);
            break;
        }
    }
    return true;
}

static bool starts_with_word(const std::string& text, size_t pos, const char* word)
{
    size_t len = strlen(word);
    if (pos + len > text.size())
    {
        return false;
    }

    for (size_t i = 0; i < len; i++)
    {
        if (tolower((unsigned char)text[pos + i]) != (unsigned char)word[i])
        {
            return false;
        }
    }
    return true;
}

static bool exponent_follows(const std::string& text, size_t pos)
{
    if (pos < text.size() && (text[pos] == '+' || text[pos] == '-'))
    {
        pos++;
    }
    return pos < text.size() && is_digit(text[pos]);
}

static bool tokenize(const std::string& text, std::vector<Token>& tokens)
{
    size_t i = 0;
    while (i < text.size())
    {
        char c = text[i];
        if (c == ' ')
        {
            i++;
            continue;
        }

        if (is_digit(c) || c == '.')
        {
            Token token;
            token.type = TokenType::NUMBER;
            size_t len = 0;
            if (!read_number(text, i, token.number, len))
            {
                return false;
            }
            tokens.push_back(token);
            i += len;
            continue;
        }

        bool matched = false;
        for (const CharToken& char_token : CHAR_TOKENS)
        {
            if (char_token.c == c)
            {
                Token token;
                token.type = char_token.type;
                tokens.push_back(token);
                i++;
                matched = true;
                break;
            }
        }

        for (size_t f = 0; !matched && f < sizeof(FUNCTIONS) / sizeof(FUNCTIONS[0]); f++)
        {
            size_t len = strlen(FUNCTIONS[f].name);
            if (text.compare(i, len, FUNCTIONS[f].name) == 0)
            {
                Token token;
                token.type = TokenType::FUNCTION;
                token.function = FUNCTIONS[f].function;
                tokens.push_back(token);
                i += len;
                matched = true;
            }
        }

        for (size_t k = 0; !matched && k < sizeof(CONSTANTS) / sizeof(CONSTANTS[0]); k++)
        {
            size_t len = strlen(CONSTANTS[k].name);
            if (text.compare(i, len, CONSTANTS[k].name) == 0)
            {
                Token token;
                token.type = TokenType::NUMBER;
                token.number = CONSTANTS[k].value;
                tokens.push_back(token);
                i += len;
                matched = true;
            }
        }

        if (!matched)
        {
            return false;
        }
    }

    Token end;
    end.type = TokenType::END;
    tokens.push_back(end);
    return true;
}

static bool read_number(const std::string& text, size_t start, double& value, size_t& len)
{
    size_t i = start;
    int digits = 0;
    int points = 0;
    while (i < text.size() && (is_digit(text[i]) || text[i] == '.'))
    {
        if (text[i] == '.')
        {
            points++;
        }
        else
        {
            digits++;
        }
        i++;
    }
    if (digits == 0 || points > 1)
    {
        return false;
    }

    if (i < text.size() && text[i] == 'E')
    {
        if (!exponent_follows(text, i + 1))
        {
            return false;
        }
        i++;
        if (text[i] == '+' || text[i] == '-')
        {
            i++;
        }
        while (i < text.size() && is_digit(text[i]))
        {
            i++;
        }
    }

    std::string number = text.substr(start, i - start);
    value = strtod(number.c_str(), nullptr);
    len = i - start;
    return true;
}

static const Token& peek(const Parser& parser)
{
    return parser.tokens[parser.index];
}

static bool fail(Parser& parser, CalcError error)
{
    if (parser.error == CalcError::NONE)
    {
        parser.error = error;
    }
    return false;
}

static bool check_value(Parser& parser, double value)
{
    if (std::isnan(value))
    {
        return fail(parser, CalcError::INVALID_INPUT);
    }
    if (std::isinf(value))
    {
        return fail(parser, CalcError::TOO_LARGE);
    }
    return true;
}

static bool parse_sum(Parser& parser, double& value)
{
    if (!parse_product(parser, value))
    {
        return false;
    }

    while (peek(parser).type == TokenType::PLUS || peek(parser).type == TokenType::MINUS)
    {
        bool add = peek(parser).type == TokenType::PLUS;
        parser.index++;

        double right = 0.0;
        if (!parse_product(parser, right))
        {
            return false;
        }

        double result = add ? value + right : value - right;
        if (std::fabs(result) < NOISE_FRACTION * std::fmax(std::fabs(value), std::fabs(right)))
        {
            result = 0.0;
        }

        value = result;
        if (!check_value(parser, value))
        {
            return false;
        }
    }

    return true;
}

static bool parse_product(Parser& parser, double& value)
{
    if (!parse_unary(parser, value))
    {
        return false;
    }

    while (true)
    {
        TokenType type = peek(parser).type;
        double right = 0.0;

        if (type == TokenType::STAR || type == TokenType::SLASH)
        {
            parser.index++;
            if (!parse_unary(parser, right))
            {
                return false;
            }

            if (type == TokenType::SLASH && right == 0.0)
            {
                return fail(parser, CalcError::DIVIDE_BY_ZERO);
            }
            value = type == TokenType::STAR ? value * right : value / right;
        }
        else if (starts_operand(type))
        {
            // Implicit multiplication: 2π, 2(3), 3sin(30).
            if (!parse_power(parser, right))
            {
                return false;
            }
            value *= right;
        }
        else
        {
            return true;
        }

        if (!check_value(parser, value))
        {
            return false;
        }
    }
}

static bool parse_unary(Parser& parser, double& value)
{
    TokenType type = peek(parser).type;
    if (type != TokenType::MINUS && type != TokenType::PLUS)
    {
        return parse_power(parser, value);
    }

    parser.index++;
    if (!parse_unary(parser, value))
    {
        return false;
    }

    if (type == TokenType::MINUS)
    {
        value = -value;
    }
    return true;
}

static bool parse_power(Parser& parser, double& value)
{
    if (!parse_postfix(parser, value))
    {
        return false;
    }

    if (peek(parser).type != TokenType::CARET)
    {
        return true;
    }

    // Right-associative, and the exponent may carry a sign: 2^-3, 2^3^2 = 2^9.
    parser.index++;
    double exponent = 0.0;
    if (!parse_unary(parser, exponent))
    {
        return false;
    }

    if (value == 0.0 && exponent < 0.0)
    {
        return fail(parser, CalcError::DIVIDE_BY_ZERO);
    }

    value = std::pow(value, exponent);
    return check_value(parser, value);
}

static bool parse_postfix(Parser& parser, double& value)
{
    if (!parse_primary(parser, value))
    {
        return false;
    }

    while (peek(parser).type == TokenType::PERCENT)
    {
        parser.index++;
        value /= PERCENT_DIVISOR;
    }
    return true;
}

static bool parse_primary(Parser& parser, double& value)
{
    const Token& token = peek(parser);
    switch (token.type)
    {
        case TokenType::NUMBER:
            parser.index++;
            value = token.number;
            return check_value(parser, value);

        case TokenType::OPEN:
            parser.index++;
            return parse_group(parser, value);

        case TokenType::FUNCTION:
        {
            CalcFunction function = token.function;
            parser.index++;
            if (peek(parser).type != TokenType::OPEN)
            {
                return fail(parser, CalcError::SYNTAX);
            }
            parser.index++;

            double argument = 0.0;
            if (!parse_group(parser, argument))
            {
                return false;
            }
            return apply_function(parser, function, argument, value);
        }

        case TokenType::PLUS:
        case TokenType::MINUS:
        case TokenType::STAR:
        case TokenType::SLASH:
        case TokenType::CARET:
        case TokenType::PERCENT:
        case TokenType::CLOSE:
        case TokenType::END:
            return fail(parser, CalcError::SYNTAX);
    }

    return fail(parser, CalcError::SYNTAX);
}

static bool parse_group(Parser& parser, double& value)
{
    // Called after '('. The ')' may be missing at the very end.
    parser.nesting++;
    if (parser.nesting > MAX_NESTING)
    {
        return fail(parser, CalcError::SYNTAX);
    }

    if (!parse_sum(parser, value))
    {
        return false;
    }

    TokenType type = peek(parser).type;
    if (type == TokenType::CLOSE)
    {
        parser.index++;
    }
    else if (type != TokenType::END)
    {
        return fail(parser, CalcError::SYNTAX);
    }

    parser.nesting--;
    return true;
}

static bool starts_operand(TokenType type)
{
    return type == TokenType::NUMBER || type == TokenType::FUNCTION || type == TokenType::OPEN;
}

static bool apply_function(Parser& parser, CalcFunction function, double argument, double& value)
{
    switch (function)
    {
        case CalcFunction::SIN:
        case CalcFunction::COS:
        case CalcFunction::TAN:
            return apply_trig(parser, function, argument, value);

        case CalcFunction::LN:
            if (argument <= 0.0)
            {
                return fail(parser, CalcError::INVALID_INPUT);
            }
            value = std::log(argument);
            break;

        case CalcFunction::LOG:
            if (argument <= 0.0)
            {
                return fail(parser, CalcError::INVALID_INPUT);
            }
            value = std::log10(argument);
            break;

        case CalcFunction::SQRT:
            if (argument < 0.0)
            {
                return fail(parser, CalcError::INVALID_INPUT);
            }
            value = std::sqrt(argument);
            break;
    }

    return check_value(parser, value);
}

static bool apply_trig(Parser& parser, CalcFunction function, double argument, double& value)
{
    double radians = argument;

    if (parser.angle_unit == AngleUnit::DEGREES)
    {
        double turn = std::fmod(argument, DEGREES_PER_TURN);
        if (turn < 0.0)
        {
            turn += DEGREES_PER_TURN;
        }

        // Exact at multiples of 90°, where converting to radians first would leave noise.
        if (std::fmod(turn, DEGREES_PER_QUARTER) == 0.0)
        {
            int quarter = (int)(turn / DEGREES_PER_QUARTER);
            if (function == CalcFunction::SIN)
            {
                value = QUARTER_SIN[quarter];
            }
            else if (function == CalcFunction::COS)
            {
                value = QUARTER_COS[quarter];
            }
            else if (quarter % 2 == 1)
            {
                return fail(parser, CalcError::INVALID_INPUT);
            }
            else
            {
                value = 0.0;
            }
            return true;
        }

        radians = turn * RADIANS_PER_DEGREE;
    }

    if (function == CalcFunction::SIN)
    {
        value = std::sin(radians);
    }
    else if (function == CalcFunction::COS)
    {
        value = std::cos(radians);
    }
    else
    {
        value = std::tan(radians);
    }

    if (std::fabs(radians) >= 1.0 && std::fabs(value) < NOISE_FRACTION * std::fabs(radians))
    {
        value = 0.0;
    }
    return check_value(parser, value);
}
