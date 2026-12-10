#include "expander.h"
#include "ast.h"
#include <cstddef>
#include <cstdlib>
#include <string>
#include <string_view>

namespace mysh
{
    std::string stripQuotes(std::string_view raw)
    {
        enum class QuoteState
        {
            Unquoted,
            SingleQuoted,
            DoubleQuoted
        };

        std::string result{};
        result.reserve(raw.size());
        QuoteState state{QuoteState::Unquoted};

        for(std::size_t i{}; i < raw.size(); ++i)
        {
            const auto c{raw[i]};

            if(state == QuoteState::Unquoted)
            {
                if(c == '\'')
                {
                    state = QuoteState::SingleQuoted;
                }

                else if(c == '"')
                {
                    state = QuoteState::DoubleQuoted;
                }

                else if(c == '\\' && i + 1 < raw.size())
                {
                    result.push_back(raw[++i]);
                }

                else
                {
                    result.push_back(c);
                }
            }

            else if(state == QuoteState::SingleQuoted)
            {
                if(c == '\'')
                {
                    state = QuoteState::Unquoted;
                }

                else
                {
                    result.push_back(c);
                }
            }

            else
            {
                if(c == '"')
                {
                    state = QuoteState::Unquoted;
                }

                else if(c == '\\' && i + 1 < raw.size())
                {
                    const char next{raw[++i]};

                    if(next == '"' || next == '\\' || next == '$' || next == '`')
                    {
                        result.push_back(next);
                    }

                    else
                    {
                        result.push_back('\\');
                        result.push_back(next);
                    }
                }

                else
                {
                    result.push_back(c);
                }
            }
        }

        return result;
    }

    std::string expandWord(std::string_view raw)
    {
        if(raw == "~" || raw.starts_with("~/"))
        {
            if(const auto home{std::getenv("HOME")}; home != nullptr && home[0] != '\0')
            {
                std::string expanded{home};
                expanded += stripQuotes(raw.substr(1));
                return expanded;
            }
        }

        return stripQuotes(raw);
    }

    void expandPipeline(Pipeline& pipeline)
    {
        for(auto& cmd : pipeline.commands)
        {
            for(auto& arg : cmd.argv)
            {
                arg = expandWord(arg);
            }
            
            for(auto& redir : cmd.redirections)
            {
                redir.target = expandWord(redir.target);
            }
        }
    }
}