#pragma once

#include "platform.hpp"

// The Matsuri theme (dev-standards themes/matsuri.md) and Kami's layout sizes at 100% scale.

constexpr Color COLOR_TITLE_BAR = { 0x16, 0x1A, 0x2B, 0xFF };
constexpr Color COLOR_WINDOW = { 0x1E, 0x22, 0x35, 0xFF };
constexpr Color COLOR_PANEL = { 0x26, 0x2B, 0x42, 0xFF };
constexpr Color COLOR_VIEWER = { 0x2A, 0x2F, 0x4A, 0xFF };
constexpr Color COLOR_FRAME = { 0x32, 0x38, 0x56, 0xFF };
constexpr Color COLOR_BORDER = { 0x3A, 0x40, 0x62, 0xFF };
constexpr Color COLOR_FRAME_HOVER = { 0x3D, 0x44, 0x66, 0xFF };
constexpr Color COLOR_ACCENT_SOFT = { 0x5B, 0x30, 0x48, 0xFF };
constexpr Color COLOR_TEXT_DISABLED = { 0x8D, 0x93, 0xB0, 0xFF };
constexpr Color COLOR_HINT = { 0xC9, 0xCC, 0xE0, 0xFF };
constexpr Color COLOR_TEXT = { 0xF6, 0xEE, 0xDF, 0xFF };
constexpr Color COLOR_ACCENT = { 0xFF, 0x5A, 0x3C, 0xFF };
constexpr Color COLOR_PATTERN = { 0x35, 0x3B, 0x5C, 0xFF };
constexpr Color COLOR_PATTERN_ACCENT = { 0xFF, 0xB6, 0x27, 0xFF };
constexpr Color COLOR_SHADOW = { 0x00, 0x00, 0x00, 140 };
constexpr Color COLOR_DIM = { 0x00, 0x00, 0x00, 89 };
constexpr Color COLOR_WINDOW_BUTTON_HOVER = { 0xFF, 0xFF, 0xFF, 30 };
constexpr Color COLOR_CLOSE_HOVER = { 0xC4, 0x2B, 0x1C, 0xFF };
constexpr Color COLOR_ON_TOOL = { 0x1E, 0x22, 0x35, 0xFF };
constexpr Color COLOR_PAPER = { 0xEC, 0xE4, 0xD2, 0xFF };
constexpr Color COLOR_BLACK = { 0x00, 0x00, 0x00, 0xFF };
constexpr Color COLOR_WHITE = { 0xFF, 0xFF, 0xFF, 0xFF };

// The page's colours: light (white like paper that prints) or dark (View > Dark page). Text
// in the "automatic" colour and the styles' colours come from here when drawn, so they never
// go into files.
struct PagePalette
{
    Color page;
    Color text;      // automatic text
    Color heading;   // headings
    Color quote;     // quote text
    Color quote_bar; // the bar left of a quote
    Color raw;       // Markdown kept as written
    Color link;      // links in the automatic colour
    Color code;      // behind inline code
    Color code_band; // behind code blocks
    Color selection; // a tint the text stays readable through
    Color caret;
    bool dark;
};

constexpr PagePalette PAGE_LIGHT = {
    { 0xFF, 0xFF, 0xFF, 0xFF }, { 0x00, 0x00, 0x00, 0xFF }, { 0x6E, 0x1E, 0x3A, 0xFF },
    { 0x5A, 0x5A, 0x5A, 0xFF }, { 0x5B, 0x30, 0x48, 0xFF }, { 0x80, 0x80, 0x80, 0xFF },
    { 0x05, 0x63, 0xC1, 0xFF }, { 0xED, 0xED, 0xED, 0xFF }, { 0xF2, 0xF2, 0xF2, 0xFF },
    { 0xF2, 0xC9, 0xD9, 0xFF }, { 0x00, 0x00, 0x00, 0xFF }, false,
};

// Dark: a sheet a shade deeper than the window, Matsuri's warm white text, vermilion headings.
constexpr PagePalette PAGE_DARK = {
    { 0x17, 0x1A, 0x29, 0xFF }, { 0xF6, 0xEE, 0xDF, 0xFF }, { 0xFF, 0x8A, 0x6E, 0xFF },
    { 0xB8, 0xBC, 0xD4, 0xFF }, { 0xFF, 0x5A, 0x3C, 0xFF }, { 0x8D, 0x93, 0xB0, 0xFF },
    { 0x7F, 0xA8, 0xF5, 0xFF }, { 0x2C, 0x31, 0x4C, 0xFF }, { 0x21, 0x25, 0x3A, 0xFF },
    { 0x55, 0x2E, 0x48, 0xFF }, { 0xF6, 0xEE, 0xDF, 0xFF }, true,
};

// Matsuri tool colours, in tool order; past 7 the sequence starts again.
constexpr Color TOOL_COLORS[] = {
    { 0xFF, 0x5A, 0x3C, 0xFF }, // vermilion
    { 0xFF, 0xB6, 0x27, 0xFF }, // marigold
    { 0xFF, 0xE1, 0x4D, 0xFF }, // lemon
    { 0x6B, 0xD6, 0x8A, 0xFF }, // mint
    { 0x35, 0xC9, 0xC9, 0xFF }, // teal
    { 0x5B, 0x8D, 0xEF, 0xFF }, // cornflower
    { 0xB5, 0x7B, 0xFF, 0xFF }, // lavender
};
constexpr int TOOL_COLOR_COUNT = (int)(sizeof(TOOL_COLORS) / sizeof(TOOL_COLORS[0]));

// Layout at 100% scale, in pixels.
constexpr float TITLE_HEIGHT = 40.0f;
constexpr float OPTIONS_HEIGHT = 44.0f;
constexpr float STATUS_HEIGHT = 28.0f;
constexpr float FIND_BAR_HEIGHT = 40.0f;
constexpr float WINDOW_BUTTON_WIDTH = 46.0f;
constexpr float ROUNDING = 8.0f;
constexpr float PADDING = 14.0f;
constexpr float SHIPPO_STEP = 30.0f;
constexpr float SHIPPO_LINE_WIDTH = 1.5f;
constexpr float SHIPPO_DOT_RADIUS = 2.5f;
constexpr float SHADOW_OFFSET = 3.0f;

// Font sizes at 100% scale.
constexpr float FONT_SIZE = 15.0f;
constexpr float SMALL_FONT_SIZE = 13.0f;
constexpr float TITLE_FONT_SIZE = 18.0f;

// Window size at 100% scale.
constexpr int WINDOW_WIDTH = 1200;
constexpr int WINDOW_HEIGHT = 800;
constexpr int MIN_WINDOW_WIDTH = 900;
constexpr int MIN_WINDOW_HEIGHT = 640;
