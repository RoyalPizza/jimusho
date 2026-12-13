// Tests for calc, built as bin\soroban-test.exe. Prints each failure and exits non-zero if any
// test failed.

#include "calc.hpp"
#include "log.hpp"

#include <cmath>
#include <cstdio>
#include <string>

constexpr double TOLERANCE = 1e-12;

struct EvaluateCase
{
    const char* expression;
    AngleUnit angle_unit;
    double expected;
};

struct ErrorCase
{
    const char* expression;
    CalcError expected;
};

struct FormatCase
{
    double value;
    const char* expected;
};

// Text typed key by key (through calc_paste), then the expected internal expression. A
// trailing '=' in the input presses equals.
struct TypingCase
{
    const char* input;
    const char* expected;
};

struct DisplayCase
{
    const char* expression;
    const char* expected;
};

static constexpr EvaluateCase EVALUATE_CASES[] = {
    { "2+3*4", AngleUnit::DEGREES, 14.0 },
    { "(2+3)*4", AngleUnit::DEGREES, 20.0 },
    { "10-4-3", AngleUnit::DEGREES, 3.0 },
    { "100/10/5", AngleUnit::DEGREES, 2.0 },
    { "2^3^2", AngleUnit::DEGREES, 512.0 },
    { "-2^2", AngleUnit::DEGREES, -4.0 },
    { "2^-1", AngleUnit::DEGREES, 0.5 },
    { "--3", AngleUnit::DEGREES, 3.0 },
    { "50%", AngleUnit::DEGREES, 0.5 },
    { "200*10%", AngleUnit::DEGREES, 20.0 },
    { "2pi", AngleUnit::DEGREES, 2.0 * 3.14159265358979323846 },
    { "2(3+1)", AngleUnit::DEGREES, 8.0 },
    { "(1+1)(2+2)", AngleUnit::DEGREES, 8.0 },
    { "3sin(30)", AngleUnit::DEGREES, 1.5 },
    { "sin(30)", AngleUnit::DEGREES, 0.5 },
    { "sin(90)", AngleUnit::DEGREES, 1.0 },
    { "sin(180)", AngleUnit::DEGREES, 0.0 },
    { "cos(90)", AngleUnit::DEGREES, 0.0 },
    { "cos(-180)", AngleUnit::DEGREES, -1.0 },
    { "tan(45)", AngleUnit::DEGREES, 1.0 },
    { "tan(180)", AngleUnit::DEGREES, 0.0 },
    { "sin(pi)", AngleUnit::RADIANS, 0.0 },
    { "cos(pi)", AngleUnit::RADIANS, -1.0 },
    { "sin(pi/2)", AngleUnit::RADIANS, 1.0 },
    { "ln(e)", AngleUnit::DEGREES, 1.0 },
    { "log(1000)", AngleUnit::DEGREES, 3.0 },
    { "sqrt(16)", AngleUnit::DEGREES, 4.0 },
    { "sqrt(2)^2", AngleUnit::DEGREES, 2.0 },
    { "sqrt(9", AngleUnit::DEGREES, 3.0 },
    { "((2+3", AngleUnit::DEGREES, 5.0 },
    { "0.1+0.2", AngleUnit::DEGREES, 0.3 },
    { "0.1+0.2-0.3", AngleUnit::DEGREES, 0.0 },
    { "1.5E3", AngleUnit::DEGREES, 1500.0 },
    { "1E-3+1", AngleUnit::DEGREES, 1.001 },
    { ".5+5.", AngleUnit::DEGREES, 5.5 },
    { "pie", AngleUnit::DEGREES, 3.14159265358979323846 * 2.71828182845904523536 },
    { "-5^2", AngleUnit::DEGREES, -25.0 },
    { "(-5)^2", AngleUnit::DEGREES, 25.0 },
    { "2*-3", AngleUnit::DEGREES, -6.0 },
};

static constexpr ErrorCase ERROR_CASES[] = {
    { "1/0", CalcError::DIVIDE_BY_ZERO },
    { "0^-1", CalcError::DIVIDE_BY_ZERO },
    { "sqrt(-1)", CalcError::INVALID_INPUT },
    { "ln(0)", CalcError::INVALID_INPUT },
    { "log(-5)", CalcError::INVALID_INPUT },
    { "tan(90)", CalcError::INVALID_INPUT },
    { "(-8)^0.5", CalcError::INVALID_INPUT },
    { "10^400", CalcError::TOO_LARGE },
    { "2+", CalcError::SYNTAX },
    { "*2", CalcError::SYNTAX },
    { "2)", CalcError::SYNTAX },
    { "1.2.3", CalcError::SYNTAX },
    { "1E", CalcError::SYNTAX },
    { "", CalcError::SYNTAX },
    { "sin", CalcError::SYNTAX },
    { "abc", CalcError::SYNTAX },
};

static constexpr FormatCase FORMAT_CASES[] = {
    { 0.0, "0" },     { -0.0, "0" },        { 14.0, "14" },
    { -2.5, "-2.5" }, { 0.1 + 0.2, "0.3" }, { 1.0 / 3.0, "0.333333333333333" },
    { 1e20, "1E20" }, { 1.5e-7, "1.5E-7" }, { 123456789012345.0, "123456789012345" },
    { 1e15, "1E15" },
};

static constexpr TypingCase TYPING_CASES[] = {
    { "2+3*4=", "14" },
    { "2+*3", "2*3" },
    { "2*-3", "2*-3" },
    { "2--3", "2-3" },
    { "05", "5" },
    { "1..5", "1.5" },
    { ".5", "0.5" },
    { "+", "" },
    { ")", "" },
    { "(2))", "(2)" },
    { "2+3=*2=", "10" },
    { "2+3=7", "7" },
    { "sin(30)", "sin(30)" },
    { "sin 30", "sin(30" },
    { "√9=", "3" },
    { "2π", "2pi" },
    { "1.5e3=", "1500" },
    { "1,234.5", "1234.5" },
    { "SQRT(4", "sqrt(4" },
    { "(2+3=", "5" },
};

static constexpr DisplayCase DISPLAY_CASES[] = {
    { "2*pi-sqrt(4)/2", "2×π−√(4)÷2" },
    { "1E-5", "1E−5" },
    { "sin(30)", "sin(30)" },
};

static int failures = 0;
static int checks = 0;

static void test_evaluate();
static void test_errors();
static void test_format();
static void test_typing();
static void test_keys();
static void test_display();
static void check(bool ok, const char* what, const char* detail);

int main()
{
    test_evaluate();
    test_errors();
    test_format();
    test_typing();
    test_keys();
    test_display();

    if (failures > 0)
    {
        log_output("FAILED: %d of %d checks", failures, checks);
        return 1;
    }

    log_output("ok: %d checks", checks);
    return 0;
}

static void test_evaluate()
{
    for (const EvaluateCase& test : EVALUATE_CASES)
    {
        double value = 0.0;
        CalcError error = calc_evaluate(test.expression, test.angle_unit, value);
        bool ok =
            error == CalcError::NONE && std::fabs(value - test.expected) <=
                                            TOLERANCE * std::fmax(1.0, std::fabs(test.expected));

        char detail[128];
        snprintf(detail, sizeof(detail), "got %.17g (error %d), expected %.17g", value, (int)error,
                 test.expected);
        check(ok, test.expression, detail);
    }
}

static void test_errors()
{
    for (const ErrorCase& test : ERROR_CASES)
    {
        double value = 0.0;
        CalcError error = calc_evaluate(test.expression, AngleUnit::DEGREES, value);

        char detail[64];
        snprintf(detail, sizeof(detail), "got error %d, expected %d", (int)error,
                 (int)test.expected);
        check(error == test.expected, test.expression, detail);
    }
}

static void test_format()
{
    for (const FormatCase& test : FORMAT_CASES)
    {
        std::string text;
        calc_format_number(test.value, text);

        char what[64];
        snprintf(what, sizeof(what), "format %.17g", test.value);
        std::string detail = "got \"" + text + "\", expected \"" + test.expected + "\"";
        check(text == test.expected, what, detail.c_str());
    }
}

static void test_typing()
{
    for (const TypingCase& test : TYPING_CASES)
    {
        Calc calc;
        std::string input = test.input;
        bool press_equals = !input.empty() && input.back() == '=';
        if (press_equals)
        {
            input.pop_back();
        }

        // Paste never evaluates, so each '=' inside the input is pressed between pastes.
        size_t start = 0;
        while (start <= input.size())
        {
            size_t end = input.find('=', start);
            if (end == std::string::npos)
            {
                calc_paste(calc, input.substr(start));
                break;
            }

            calc_paste(calc, input.substr(start, end - start));
            calc_press(calc, CalcKey::EQUALS);
            start = end + 1;
        }

        if (press_equals)
        {
            calc_press(calc, CalcKey::EQUALS);
        }

        std::string detail = "got \"" + calc.expression + "\", expected \"" + test.expected + "\"";
        check(calc.expression == test.expected, test.input, detail.c_str());
    }
}

static void test_keys()
{
    // ± toggles the sign of the last number.
    Calc calc;
    calc_paste(calc, "5-3");
    calc_press(calc, CalcKey::NEGATE);
    check(calc.expression == "5--3", "negate after minus", calc.expression.c_str());
    calc_press(calc, CalcKey::NEGATE);
    check(calc.expression == "5-3", "negate twice", calc.expression.c_str());

    calc = Calc();
    calc_paste(calc, "2(3)");
    calc_press(calc, CalcKey::NEGATE);
    check(calc.expression == "2*-(3)", "negate group after operand", calc.expression.c_str());

    calc = Calc();
    calc_paste(calc, "2*sin(30)");
    calc_press(calc, CalcKey::NEGATE);
    check(calc.expression == "2*-sin(30)", "negate function", calc.expression.c_str());

    // Backspace removes whole names.
    calc = Calc();
    calc_paste(calc, "2+sin(");
    calc_press(calc, CalcKey::BACKSPACE);
    check(calc.expression == "2+", "backspace function", calc.expression.c_str());
    calc_press(calc, CalcKey::PI);
    calc_press(calc, CalcKey::BACKSPACE);
    check(calc.expression == "2+", "backspace pi", calc.expression.c_str());

    // A negative result continued with ^ squares the whole result.
    calc = Calc();
    calc_paste(calc, "2-7");
    calc_press(calc, CalcKey::EQUALS);
    calc_press(calc, CalcKey::POWER);
    calc_press(calc, CalcKey::DIGIT_2);
    calc_press(calc, CalcKey::EQUALS);
    check(calc.expression == "25", "negative result squared", calc.expression.c_str());

    // An error keeps the expression for fixing.
    calc = Calc();
    calc_paste(calc, "1/0");
    calc_press(calc, CalcKey::EQUALS);
    check(calc.error == CalcError::DIVIDE_BY_ZERO && calc.expression == "1/0",
          "error keeps expression", calc.expression.c_str());
    calc_press(calc, CalcKey::BACKSPACE);
    calc_press(calc, CalcKey::DIGIT_4);
    calc_press(calc, CalcKey::EQUALS);
    check(calc.error == CalcError::NONE && calc.expression == "0.25", "error fixed",
          calc.expression.c_str());

    // Angle unit.
    calc = Calc();
    calc_press(calc, CalcKey::ANGLE_UNIT);
    calc_paste(calc, "cos(pi)");
    calc_press(calc, CalcKey::EQUALS);
    check(calc.expression == "-1", "radians", calc.expression.c_str());

    // Clear keeps the angle unit.
    calc_press(calc, CalcKey::CLEAR);
    check(calc.expression.empty() && calc.previous.empty() &&
              calc.angle_unit == AngleUnit::RADIANS,
          "clear", calc.expression.c_str());
}

static void test_display()
{
    for (const DisplayCase& test : DISPLAY_CASES)
    {
        std::string text;
        calc_display_text(test.expression, text);
        std::string detail = "got \"" + text + "\", expected \"" + test.expected + "\"";
        check(text == test.expected, test.expression, detail.c_str());
    }
}

static void check(bool ok, const char* what, const char* detail)
{
    checks++;
    if (!ok)
    {
        failures++;
        log_output("FAIL %s: %s", what, detail);
    }
}
