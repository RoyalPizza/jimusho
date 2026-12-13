#pragma once

#include "document.hpp"

#include <string>
#include <vector>

// Markdown, Kami's own reader and writer (docs/design.md, section 10.6). Portable code.
// Text is UTF-8 with '\n' line endings (text_file does encodings and line endings).

// Space after each block when Markdown is shown, in points (the look only; never written).
constexpr float MARKDOWN_BLOCK_SPACE = 8.0f;

// Reads Markdown into paragraphs. Pictures get their path and alternative text only; the app
// loads their bytes. Each paragraph remembers the text it came from, so unchanged paragraphs
// are written back exactly.
void markdown_read(const std::string& text, Fragment& out);

// Writes paragraphs as Markdown. Pictures without a path (pasted, or from RTF) can't be
// written; dropped counts them.
void markdown_write(const std::vector<Paragraph>& paragraphs, const std::vector<Picture>& pictures,
                    std::string& out, int& dropped);
