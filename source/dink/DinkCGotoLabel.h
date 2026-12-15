#ifndef DINKC_GOTO_LABEL_H
#define DINKC_GOTO_LABEL_H

#include <cctype>
#include <string>

namespace DinkC
{
inline std::string GotoLabel(const char *target)
{
    std::string label(target);
    const auto last = label.find_last_not_of(" \t\r\n");
    if (last == std::string::npos)
        return {};

    label.resize(last + 1);
    if (label.back() == ';')
        label.pop_back();
    if (label.empty())
        return {};

    label += ':';
    return label;
}

inline bool MatchesGotoLabel(const char *line, const std::string &label)
{
    if (label.empty())
        return false;

    // Match the colon too, so a command or a longer label cannot win.
    for (const unsigned char expected : label)
    {
        const unsigned char actual = *line++;
        if (!actual || std::tolower(actual) != std::tolower(expected))
            return false;
    }
    return true;
}
}

#endif
