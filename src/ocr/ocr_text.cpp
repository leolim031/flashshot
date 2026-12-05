#include "common.h"
#include "ocr/ocr_text.h"

namespace ocrtext {

bool IsCjk(wchar_t c) {
    return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF);
}

static bool IsCjkPunct(wchar_t c) { return (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF00 && c <= 0xFFEF); }
static bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

bool HasCjk(const std::wstring& s) {
    for (wchar_t c : s)
        if (IsCjk(c)) return true;
    return false;
}

int CountCjkLetters(const std::wstring& s) {
    int n = 0;
    for (wchar_t c : s)
        if ((c >= 0x3040 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF)) ++n;
    return n;
}

std::wstring Tidy(const std::wstring& line) {
    // The CJK recognisers read "1.5" as "1 · 5" and "2-3" as "2 一 3": between two digits those are a dot and a dash.
    std::wstring src;
    src.reserve(line.size());
    for (size_t i = 0; i < line.size(); ++i) {
        const wchar_t c = line[i];
        if ((c == 0x00B7 || c == 0x4E00) && !src.empty()) {
            size_t a = src.size();
            if (src[a - 1] == L' ') --a;
            size_t b = i + 1;
            if (b < line.size() && line[b] == L' ') ++b;
            if (a > 0 && IsDigit(src[a - 1]) && b < line.size() && IsDigit(line[b])) {
                src.resize(a);
                src.push_back(c == 0x00B7 ? L'.' : L'-');
                i = b - 1;
                continue;
            }
        }
        src.push_back(c);
    }
    // They also put a space between every character: drop it between two CJK characters and next to CJK punctuation.
    std::wstring out;
    out.reserve(src.size());
    for (size_t i = 0; i < src.size(); ++i) {
        if (src[i] != L' ') {
            out.push_back(src[i]);
            continue;
        }
        size_t j = i;
        while (j < src.size() && src[j] == L' ') ++j;
        if (!out.empty() && j < src.size()) {   // runs collapse, edges trim
            const wchar_t p = out.back(), n = src[j];
            if (!((IsCjk(p) && IsCjk(n)) || IsCjkPunct(p) || IsCjkPunct(n))) out.push_back(L' ');
        }
        i = j - 1;
    }
    return out;
}

}   // namespace ocrtext
