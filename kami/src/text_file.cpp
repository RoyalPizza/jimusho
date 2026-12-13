#include "text_file.hpp"

#include "document.hpp"

// Windows-1252 differs from Latin-1 only in 0x80-0x9F. Unused bytes map to themselves.
static const uint16_t WINDOWS_1252_HIGH[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
    0x2039, 0x0152, 0x008D, 0x017D, 0x008F, 0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
    0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
};

static bool valid_utf8(const std::string& bytes, size_t start);
static void decode_utf16(const std::string& bytes, size_t start, bool little_endian,
                         std::string& utf8);
static void encode_utf16(const std::string& utf8, bool little_endian, std::string& bytes);
static void put_unit(std::string& bytes, uint32_t unit, bool little_endian);

void text_decode(const std::string& bytes, std::string& utf8, TextInfo& info)
{
    std::string raw;
    if (bytes.size() >= 2 && (uint8_t)bytes[0] == 0xFF && (uint8_t)bytes[1] == 0xFE)
    {
        info.encoding = TextEncoding::UTF16_LE;
        decode_utf16(bytes, 2, true, raw);
    }
    else if (bytes.size() >= 2 && (uint8_t)bytes[0] == 0xFE && (uint8_t)bytes[1] == 0xFF)
    {
        info.encoding = TextEncoding::UTF16_BE;
        decode_utf16(bytes, 2, false, raw);
    }
    else if (bytes.size() >= 3 && (uint8_t)bytes[0] == 0xEF && (uint8_t)bytes[1] == 0xBB &&
             (uint8_t)bytes[2] == 0xBF)
    {
        // A BOM promises UTF-8; if the rest breaks the promise, fall back like any file.
        if (valid_utf8(bytes, 3))
        {
            info.encoding = TextEncoding::UTF8_BOM;
            raw = bytes.substr(3);
        }
        else
        {
            info.encoding = TextEncoding::WINDOWS_1252;
        }
    }
    else if (valid_utf8(bytes, 0))
    {
        info.encoding = TextEncoding::UTF8;
        raw = bytes;
    }
    else
    {
        info.encoding = TextEncoding::WINDOWS_1252;
    }

    if (info.encoding == TextEncoding::WINDOWS_1252)
    {
        raw.clear();
        for (char c : bytes)
        {
            utf8_append(raw, windows_1252_to_unicode((uint8_t)c));
        }
    }

    // Line endings: CRLF, lone LF or lone CR all become '\n'; remember which the file used.
    utf8.clear();
    utf8.reserve(raw.size());
    size_t crlf_count = 0;
    size_t lf_count = 0;
    for (size_t i = 0; i < raw.size(); i++)
    {
        char c = raw[i];
        if (c == '\r')
        {
            if (i + 1 < raw.size() && raw[i + 1] == '\n')
            {
                i++;
                crlf_count++;
            }
            utf8.push_back('\n');
            continue;
        }
        if (c == '\n')
        {
            lf_count++;
        }
        utf8.push_back(c);
    }
    info.crlf = crlf_count >= lf_count;
}

void text_encode(const std::string& utf8, const TextInfo& info, std::string& bytes)
{
    std::string text;
    text.reserve(utf8.size() + utf8.size() / 16);
    for (char c : utf8)
    {
        if (c == '\n' && info.crlf)
        {
            text.push_back('\r');
        }
        text.push_back(c);
    }

    bytes.clear();
    switch (info.encoding)
    {
        case TextEncoding::UTF8:
        case TextEncoding::WINDOWS_1252:
            bytes = text;
            return;
        case TextEncoding::UTF8_BOM:
            bytes = "\xEF\xBB\xBF" + text;
            return;
        case TextEncoding::UTF16_LE:
            bytes = "\xFF\xFE";
            encode_utf16(text, true, bytes);
            return;
        case TextEncoding::UTF16_BE:
            bytes = "\xFE\xFF";
            encode_utf16(text, false, bytes);
            return;
    }
}

uint32_t windows_1252_to_unicode(uint8_t byte)
{
    if (byte >= 0x80 && byte < 0xA0)
    {
        return WINDOWS_1252_HIGH[byte - 0x80];
    }
    return byte;
}

uint8_t unicode_to_windows_1252(uint32_t codepoint)
{
    if (codepoint < 0x80 || (codepoint >= 0xA0 && codepoint < 0x100))
    {
        return (uint8_t)codepoint;
    }
    for (int i = 0; i < 32; i++)
    {
        if (WINDOWS_1252_HIGH[i] == codepoint)
        {
            return (uint8_t)(0x80 + i);
        }
    }
    return 0;
}

static bool valid_utf8(const std::string& bytes, size_t start)
{
    size_t i = start;
    while (i < bytes.size())
    {
        uint8_t c = (uint8_t)bytes[i];
        size_t extra = 0;
        if (c < 0x80)
        {
            i++;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF)
        {
            extra = 1;
        }
        else if (c >= 0xE0 && c <= 0xEF)
        {
            extra = 2;
        }
        else if (c >= 0xF0 && c <= 0xF4)
        {
            extra = 3;
        }
        else
        {
            return false;
        }
        if (i + extra >= bytes.size())
        {
            return false;
        }
        for (size_t k = 1; k <= extra; k++)
        {
            if (((uint8_t)bytes[i + k] & 0xC0) != 0x80)
            {
                return false;
            }
        }
        i += extra + 1;
    }
    return true;
}

static void decode_utf16(const std::string& bytes, size_t start, bool little_endian,
                         std::string& utf8)
{
    utf8.clear();
    uint32_t high = 0;
    for (size_t i = start; i + 1 < bytes.size(); i += 2)
    {
        uint8_t a = (uint8_t)bytes[i];
        uint8_t b = (uint8_t)bytes[i + 1];
        uint32_t unit = little_endian ? (uint32_t)(a | (b << 8)) : (uint32_t)((a << 8) | b);
        if (unit >= 0xD800 && unit <= 0xDBFF)
        {
            high = unit;
            continue;
        }
        if (unit >= 0xDC00 && unit <= 0xDFFF)
        {
            if (high != 0)
            {
                utf8_append(utf8, 0x10000 + ((high - 0xD800) << 10) + (unit - 0xDC00));
            }
            high = 0;
            continue;
        }
        high = 0;
        utf8_append(utf8, unit);
    }
}

static void encode_utf16(const std::string& utf8, bool little_endian, std::string& bytes)
{
    size_t length = 0;
    for (size_t i = 0; i < utf8.size(); i += length)
    {
        uint32_t codepoint = utf8_decode(utf8, i, length);
        if (codepoint >= 0x10000)
        {
            codepoint -= 0x10000;
            put_unit(bytes, 0xD800 + (codepoint >> 10), little_endian);
            put_unit(bytes, 0xDC00 + (codepoint & 0x3FF), little_endian);
        }
        else
        {
            put_unit(bytes, codepoint, little_endian);
        }
    }
}

static void put_unit(std::string& bytes, uint32_t unit, bool little_endian)
{
    char low = (char)(unit & 0xFF);
    char high = (char)((unit >> 8) & 0xFF);
    bytes.push_back(little_endian ? low : high);
    bytes.push_back(little_endian ? high : low);
}
