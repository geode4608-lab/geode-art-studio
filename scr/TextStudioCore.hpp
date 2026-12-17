#pragma once

#include <Geode/Geode.hpp>
#include <string>
#include <vector>

namespace text_studio {
    std::vector<std::string> getFontPaths();
    std::vector<std::string> getFontNames();

    int getSelectedFont();
    void setSelectedFont(int index);

    bool importFont(asp::fs::Path const& source);
    void removeFont(int index);
}