#pragma once

#include "token.h"
#include "ast.h"
#include <optional>
#include <string>
#include <vector>

namespace mysh
{
    struct ParseResult
    {
        std::optional<Pipeline> ast{};
        std::string errorMsg{};
    };
    
    ParseResult parseTokens(std::vector<Token> tokens);
}