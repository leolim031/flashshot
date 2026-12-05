#pragma once
#include "common.h"

// Text clean-up for OCR output: pure logic, unit tested.
namespace ocrtext {
bool IsCjk(wchar_t c);
bool HasCjk(const std::wstring& s);
int CountCjkLetters(const std::wstring& s);   // ideographs, kana, hangul: not punctuation
// The CJK recognisers put a space between every character; drop the ones between two CJK characters.
std::wstring Tidy(const std::wstring& line);
}
