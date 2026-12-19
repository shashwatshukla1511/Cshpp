#pragma once

#include "ast.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mysh
{
    class Executor
    {
    private:
        bool should_exit_{false};
        int last_status_{};
        
        bool applyRedirections(const std::vector<Redirection>& redirections);
        std::optional<std::string> resolvePath(const std::string& cmd) const;
        bool isBuiltin(std::string_view cmd) const;
        int runBuiltin(const SimpleCommand& command, bool in_pipeline);
        void runSingleBuiltin(const SimpleCommand& command);

    public:
        void execute(const Pipeline& pipeline);
        bool shouldExit() const;
        int lastStatus() const;
    };
}
