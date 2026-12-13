#pragma once

#include "document.hpp"

#include <string>
#include <vector>

// Rich Text Format, Kami's own reader and writer (docs/design.md, section 6.3). Portable code.

// True if data starts like an RTF file.
bool rtf_detect(const std::string& data);

// Reads RTF into paragraphs and pictures: the text and the formats Kami knows (with styles
// from the style sheet, lists, links and PNG or JPEG pictures); everything else (headers,
// other fields, metafile pictures) is skipped. Returns false if data isn't RTF.
bool rtf_read(const std::string& data, Fragment& out);

// Writes paragraphs (with the pictures their runs point to) as RTF that WordPad and Word open.
void rtf_write(const std::vector<Paragraph>& paragraphs, const std::vector<Picture>& pictures,
               std::string& out);
