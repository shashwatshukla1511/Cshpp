#pragma once

#include <string>
#include <vector>

namespace mysh
{
    enum class RedirectType
    {
        Read,    // <
        Trucate, // >
        Append   // >>
    };

    //eg. > out.txt or 2 >> out.txt.
    struct Redirection
    {
        int fd{1};
        RedirectType type{RedirectType::Trucate};
        std::string target{};
    };  
    
    //argv[0] contains the command name
    //eg. echo hello > out1.txt 2>> out2.txt
    struct SimpleCommand
    {
        std::vector<std::string> argv{};
        std::vector<Redirection> redirections{};
    };
    
    //Cmd1 | Cmd2 | ... 
    struct Pipeline
    {
        std::vector<SimpleCommand> commands{};
        bool background{false};
    };
}