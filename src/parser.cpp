#include "parser.h"
#include "token.h"
#include "ast.h"
#include <cstddef>
#include <charconv>
#include <vector>
#include <string>
#include <utility>
#include <optional>
#include <string_view>

namespace mysh
{
    class Parser
    {
    
    private:

        std::size_t current{};
        std::string errorMessage{};
        std::vector<Token> tokens;

        const Token& peek() const
        {
            return tokens[current];
        }

        Token& previous()
        {
            return tokens[current - 1];
        }

        bool isAtEnd() const
        {
            return current >= tokens.size() || peek().type == TokenType::END_OF_FILE;        
        }

        const Token& advance()
        {
            if(!isAtEnd())
            {
                ++current;
            }

            return previous();
        }

        bool checkType(TokenType type) const
        {
            return !isAtEnd() && peek().type == type;
        }

        bool match(TokenType type) 
        {
            if(!checkType(type))
                return false;

            advance();
            return true;
        }

        void setError(std::string_view message)
        {
            if(errorMessage.empty())
                errorMessage = message;
        }

        std::optional<Redirection> parse_redirection()
        {
            int fd{1};
            bool hasExplicitFd{false};

            if(match(TokenType::IO_NUMBER))
            {
                hasExplicitFd = true;
                const std::string& num{previous().lexeme};
                auto [ptr, ec]{std::from_chars(num.data(), num.data() + num.size(), fd)};
                
                if(ec != std::errc{})
                {
                    setError("File Descriptor out of range");
                    return std::nullopt;
                }
            }

            RedirectType type{};

            if(match(TokenType::GREAT))
            {
                type = RedirectType::Truncate;
            }

            else if(match(TokenType::DGREAT))
            {
                type = RedirectType::Append;
            }

            else if(match(TokenType::LESS))
            {
                type = RedirectType::Read;
                if(!hasExplicitFd)
                {
                    fd = 0;
                }
            }

            else
            {
                setError("Expected redirection operator");
                return std::nullopt;
            }

            if(!match(TokenType::WORD))
            {
                setError("Expected filename after redirection");
                return std::nullopt;
            }

            return Redirection{fd, type, std::move(previous().lexeme)};
        }

        std::optional<SimpleCommand> parse_simpleCommand()
        {
            std::vector<std::string> argv{};
            std::vector<Redirection> redirections{};

            while(true)
            {
                if(match(TokenType::WORD))
                {
                    argv.emplace_back(std::move(previous().lexeme));
                }

                else if(checkType(TokenType::IO_NUMBER) || checkType(TokenType::LESS) ||
                        checkType(TokenType::GREAT) || checkType(TokenType::DGREAT))
                {
                    auto redir{parse_redirection()};

                    if(!redir)
                    {
                        return std::nullopt;
                    }

                    redirections.emplace_back(std::move(*redir));
                }

                else
                    break;
            }

            if(argv.empty())
            {
                setError("Expected command");
                return std::nullopt;
            }

            return SimpleCommand{std::move(argv), std::move(redirections)};
        }

        std::optional<Pipeline> parse_pipeline()
        {
            std::vector<SimpleCommand> commands{};

            {
                auto cmd{parse_simpleCommand()};

                if(!cmd)
                    return std::nullopt;

                commands.emplace_back(std::move(*cmd));
            }

            while(match(TokenType::PIPE))
            {
                auto cmd{parse_simpleCommand()};

                if(!cmd)
                    return std::nullopt;

                commands.emplace_back(std::move(*cmd));
            }

            return Pipeline{std::move(commands), (match(TokenType::AMPERSAND))};
        }

    public:

        explicit Parser(std::vector<Token> toks) : tokens{std::move(toks)}
        {}

        ParseResult parse_commandLine()
        {
            if(isAtEnd())
                return ParseResult{};

            auto pipeline{parse_pipeline()};

            if(!pipeline)
            {
                return ParseResult{std::nullopt, std::move(errorMessage)};
            }

            if(!isAtEnd())
            {
                setError("Unexpected Token");
                return ParseResult{std::nullopt, std::move(errorMessage)};
            }

            return ParseResult{std::move(pipeline), std::string{}};
        }
    };
    
    ParseResult parseTokens(std::vector<Token> tokens)
    {
        return Parser{std::move(tokens)}.parse_commandLine();
    }
}