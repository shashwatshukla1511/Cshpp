#pragma once
#include <string>

namespace mysh
{
    enum class TokenType
    {
        WORD, 
        PIPE, // |
        AMPERSAND, // &
        LESS, // <
        GREAT, // > 
        DGREAT, // >>
        IO_NUMBER,
        END_OF_FILE,
        ERROR
    };  
    
    struct Token
    {
        TokenType type;
        std::string lexeme;
    };
}