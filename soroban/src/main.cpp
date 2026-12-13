// Soroban: a small scientific calculator.
//
// soroban.exe                      opens the calculator.
// soroban.exe --screenshot out.png draws one frame into out.png and exits, without showing the
//     window. With it: --input TEXT types TEXT first (as if pasted), --equals then presses =,
//     --hover N draws keypad key N (0 = top left, row by row) as hovered.

#include "calc.hpp"
#include "log.hpp"
#include "platform.hpp"
#include "ui.hpp"

#include <cstdlib>
#include <string>
#include <vector>

constexpr const char* APP_TITLE = "Soroban";

struct Options
{
    std::string screenshot_path;
    std::string input;
    bool equals = false;
    int hover_key = -1;
};

static bool parse_options(const std::vector<std::string>& args, Options& options);
static void run_window(Ui& ui, Calc& calc);
static bool take_screenshot(Ui& ui, Calc& calc, const Options& options);

int main()
{
    std::vector<std::string> args;
    platform_get_arguments(args);

    Options options;
    if (!parse_options(args, options))
    {
        log_error("usage: soroban [--screenshot out.png [--input TEXT] [--equals] [--hover N]]");
        return 1;
    }

    if (!platform_init())
    {
        platform_show_error("Soroban could not start: Direct2D or DirectWrite is unavailable.");
        return 1;
    }

    bool screenshot = !options.screenshot_path.empty();
    int width = 0;
    int height = 0;
    ui_window_size(width, height);
    if (!platform_create_window(APP_TITLE, width, height, !screenshot))
    {
        platform_show_error("Soroban could not open its window.");
        platform_shutdown();
        return 1;
    }

    Ui ui;
    ui_init(ui);
    Calc calc;

    int result = 0;
    if (screenshot)
    {
        result = take_screenshot(ui, calc, options) ? 0 : 1;
    }
    else
    {
        run_window(ui, calc);
    }

    platform_shutdown();
    return result;
}

static bool parse_options(const std::vector<std::string>& args, Options& options)
{
    for (size_t i = 1; i < args.size(); i++)
    {
        const std::string& arg = args[i];
        bool has_value = i + 1 < args.size();

        if (arg == "--screenshot" && has_value)
        {
            options.screenshot_path = args[++i];
        }
        else if (arg == "--input" && has_value)
        {
            options.input = args[++i];
        }
        else if (arg == "--equals")
        {
            options.equals = true;
        }
        else if (arg == "--hover" && has_value)
        {
            options.hover_key = atoi(args[++i].c_str());
            if (options.hover_key < 0 || options.hover_key >= ui_key_count())
            {
                return false;
            }
        }
        else
        {
            return false;
        }
    }

    // The test options only make sense with a screenshot.
    bool test_options = !options.input.empty() || options.equals || options.hover_key >= 0;
    return !test_options || !options.screenshot_path.empty();
}

static void run_window(Ui& ui, Calc& calc)
{
    while (!ui.quit)
    {
        // Sleep until something happens, then handle everything that is waiting before
        // drawing once.
        PlatformEvent event;
        platform_wait_event(event);
        bool redraw = ui_handle_event(ui, calc, event);

        while (!ui.quit && platform_poll_event(event))
        {
            if (ui_handle_event(ui, calc, event))
            {
                redraw = true;
            }
        }

        if (redraw && !ui.quit)
        {
            platform_begin_frame(UI_CLEAR_COLOR);
            ui_draw(ui, calc);
            if (!platform_end_frame())
            {
                log_warning("frame was not drawn; retrying on the next event");
            }
        }
    }
}

static bool take_screenshot(Ui& ui, Calc& calc, const Options& options)
{
    calc_paste(calc, options.input);
    if (options.equals)
    {
        calc_press(calc, CalcKey::EQUALS);
    }
    if (options.hover_key >= 0)
    {
        ui.hover.target = UiTarget::KEY;
        ui.hover.key = options.hover_key;
    }

    if (!platform_begin_capture(UI_CLEAR_COLOR))
    {
        return false;
    }
    ui_draw(ui, calc);
    if (!platform_end_capture(options.screenshot_path.c_str()))
    {
        log_error("could not save %s", options.screenshot_path.c_str());
        return false;
    }

    log_info("saved %s", options.screenshot_path.c_str());
    return true;
}
