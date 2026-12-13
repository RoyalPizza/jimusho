#pragma once

#include <cstdint>
#include <string>

// The calculator: the expression being typed, what each key does to it, and evaluation. No
// platform code.
//
// Expressions are stored in an internal ASCII form that the evaluator reads and the clipboard
// gets: "2*sin(30)-pi". calc_display_text turns it into what the user sees: "2×sin(30)−π".
// Internal tokens: digits, '.', 'E' (exponent, as in 1.5E20), + - * / ^ % ( ), the constants
// "pi" and "e", and the functions "sin(" "cos(" "tan(" "ln(" "log(" "sqrt(".

enum class CalcKey
{
    DIGIT_0,
    DIGIT_1,
    DIGIT_2,
    DIGIT_3,
    DIGIT_4,
    DIGIT_5,
    DIGIT_6,
    DIGIT_7,
    DIGIT_8,
    DIGIT_9,
    POINT,
    ADD,
    SUBTRACT,
    MULTIPLY,
    DIVIDE,
    POWER,
    PERCENT,
    OPEN_PAREN,
    CLOSE_PAREN,
    SIN,
    COS,
    TAN,
    LN,
    LOG,
    SQRT,
    PI,
    E,
    NEGATE,
    CLEAR,
    BACKSPACE,
    EQUALS,
    ANGLE_UNIT,
};

enum class AngleUnit
{
    DEGREES,
    RADIANS,
};

enum class CalcError
{
    NONE,
    SYNTAX,
    DIVIDE_BY_ZERO,
    INVALID_INPUT, // outside a function's domain: sqrt(-1), ln(0), tan(90°)
    TOO_LARGE,
};

struct Calc
{
    std::string expression;            // internal form; after '=' it holds the result
    std::string previous;              // the last expression '=' evaluated, "" if none
    CalcError error = CalcError::NONE; // error from the last '=', shown until the next key
    AngleUnit angle_unit = AngleUnit::DEGREES;
    bool showing_result = false; // expression is the result of '='
};

// Applies one key press.
void calc_press(Calc& calc, CalcKey key);

// Applies a typed character (digits, operators, parentheses, '='). Returns false if the
// character means nothing to the calculator.
bool calc_type_char(Calc& calc, uint32_t codepoint);

// Types pasted text: numbers, operators, function and constant names ("sin", "π", "sqrt"), and
// exponents ("1.5e20"). Anything else is skipped.
void calc_paste(Calc& calc, const std::string& text);

// Evaluates an expression in internal form. Missing closing parentheses at the end are allowed.
// Returns CalcError::NONE and the value in value on success.
CalcError calc_evaluate(const std::string& expression, AngleUnit angle_unit, double& value);

// Formats a finite value as shown and as stored after '=': at most 15 significant digits,
// exponent form "1.5E20" for very large or small values, never "-0".
void calc_format_number(double value, std::string& text);

// Turns an internal expression into display text (UTF-8): × ÷ − π √.
void calc_display_text(const std::string& expression, std::string& text);
