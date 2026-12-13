#pragma once

#include <cstdint>
#include <string>

// Plain text files: which encoding and line endings they use (docs/design.md, section 6.3).

enum class TextEncoding
{
    UTF8,
    UTF8_BOM,
    UTF16_LE,
    UTF16_BE,
    WINDOWS_1252,
};

struct TextInfo
{
    TextEncoding encoding = TextEncoding::UTF8;
    bool crlf = true; // Windows line endings
};

// Decodes a file's bytes to UTF-8 with '\n' line endings, and says how it was stored.
void text_decode(const std::string& bytes, std::string& utf8, TextInfo& info);

// Encodes UTF-8 text with '\n' line endings back the way info says. UTF-8 files are saved
// without a BOM unless they had one; Windows-1252 files are saved as UTF-8 so no character is
// lost.
void text_encode(const std::string& utf8, const TextInfo& info, std::string& bytes);

// Windows-1252 byte to Unicode, and back (0 if the character has no Windows-1252 byte).
uint32_t windows_1252_to_unicode(uint8_t byte);
uint8_t unicode_to_windows_1252(uint32_t codepoint);
