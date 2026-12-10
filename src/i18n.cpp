#include "common.h"
#include "i18n.h"

namespace i18n {
namespace {
struct Entry {
    const wchar_t* zh;
    const wchar_t* en;
};
const Entry kTable[] = {
#define FS_ROW(id, zh, en) { zh, en },
    FS_STRINGS(FS_ROW)
#undef FS_ROW
};
static_assert(std::size(kTable) == (size_t)S::Count);

Lang g_lang = Lang::Zh;
}   // namespace

void SetLang(Lang l) { g_lang = l; }
Lang Current() { return g_lang; }

const wchar_t* Get(S s, Lang l) {
    const int i = (int)s;
    if (i < 0 || i >= (int)S::Count) return L"";
    return l == Lang::En ? kTable[i].en : kTable[i].zh;
}

const wchar_t* T(S s) { return Get(s, g_lang); }

const wchar_t* LangName(Lang l) { return l == Lang::En ? L"English" : L"简体中文"; }

Lang SystemDefault() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE ? Lang::Zh : Lang::En; }

Lang FromConfig(int v) { return v == (int)Lang::Zh ? Lang::Zh : Lang::En; }
}   // namespace i18n
