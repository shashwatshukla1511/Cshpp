#pragma once

#include "ast.h"
#include <optional>
#include <string>
#include <vector>

namespace mysh
{
    class Executor
    {
        
    private:

        bool applyRedirections(const std::vector<Redirection>& redirections);
        std::optional<std::string> resolvePath(const std::string& cmd) const;

    public:
        void execute(const Pipeline& pipeline);
    };
}
