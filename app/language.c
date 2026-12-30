/* SPDX-License-Identifier: MIT */
#include "view.h"

const char *tr(enum TextId id)
{
    static const char *const messages[T_COUNT][LANG_COUNT] = {
#define MESSAGE(id, fr, en, es, it, de) [T_##id] = {fr, en, es, it, de},
#include "messages.def"
#undef MESSAGE
    };
    return messages[id][ui.language];
}

char decimal_separator(void)
{
    return ui.language == LANG_EN ? '.' : ',';
}
