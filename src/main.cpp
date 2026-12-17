#include "scanner.h"
#include "parser.h"
#include "expander.h"
#include "executor.h"
#include <iostream>
#include <vector>
#include <string>

int main()
{
    mysh::Executor executor{};

    while(true)
    {
        std::cout << "$ " << std::flush;
        std::string command;

        if(!std::getline(std::cin, command))
            break;

        std::vector<mysh::Token> tokens{mysh::scanTokens(command)};
        mysh::ParseResult parsed{mysh::parseTokens(std::move(tokens))};

        if(!parsed.errorMsg.empty())
        {
            std::cerr << parsed.errorMsg << std::endl;
            continue;
        }

        if(!parsed.ast)
            continue;

        mysh::Pipeline& pipeline{*parsed.ast};
        mysh::expandPipeline(pipeline);
        executor.execute(pipeline);
    }

    return 0;
}
