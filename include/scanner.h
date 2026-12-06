#pragma once
#include <vector>
#include <string_view>

namespace mysh
{
    struct Token;
    std::vector<Token> scanTokens(std::string_view source);
}