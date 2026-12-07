#include "scanner.h"
#include "token.h"
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mysh
{
    class Scanner
    {

    private:

        std::string_view source;
        std::size_t start{};
        std::size_t current{};
        std::vector<Token> tokens;
        
        bool isAtEnd() const
        {
            return (current >= source.length());
        }

        char advance()
        {
            return source[current++];
        }

        void addToken(TokenType type)
        {
            std::string lex{source.substr(start, current - start)};
            tokens.emplace_back(type, std::move(lex));
        }

        char peek() const
        {
            if(isAtEnd())
                return '\0';

            return source[current];
        }

        bool match(char exp)
        {
            if(!isAtEnd() && source[current] == exp)
            {
                ++current;
                return true;
            }

            return false;
        }

        void addToken(TokenType type, std::string_view message)
        {
            tokens.emplace_back(type, std::string{message});
        }

        void scanWord(char c)
        {
            enum class QuoteState
            {
                Unquoted,
                SingleQuoted,
                DoubleQuoted
            };

            QuoteState state{QuoteState::Unquoted};
            bool hasQuotesOrEscapes{false};

            if(c == '\'')
            {
                state = QuoteState::SingleQuoted;
                hasQuotesOrEscapes = true;
            }
            
            else if(c == '"')
            {
                state = QuoteState::DoubleQuoted;
                hasQuotesOrEscapes = true;
            }

            else if(c == '\\')
            {
                hasQuotesOrEscapes = true;
                if(isAtEnd())
                {
                    addToken(TokenType::ERROR, "Trailing backslash");
                    return;
                }

                advance();
            }

            while(true)
            {
                if(state == QuoteState::Unquoted)
                {
                    const char next{peek()};
                    if(isAtEnd() || next == ' ' || next == '\t' || next == '\r' || next == '\n' || 
                       next == '|' || next == '&' || next == '>' || next == '<')
                    {
                        break;
                    }

                    advance();

                    if(next == '\'')
                    {
                        state = QuoteState::SingleQuoted;
                        hasQuotesOrEscapes = true;
                    }

                    else if(next == '"')
                    {
                        state = QuoteState::DoubleQuoted;
                        hasQuotesOrEscapes = true;
                    }

                    else if(next == '\\')
                    {
                        hasQuotesOrEscapes = true;
                        if(isAtEnd())
                        {
                            addToken(TokenType::ERROR, "Trailing backslash");
                            return;
                        }

                        advance();
                    }
                }

                else if(state == QuoteState::SingleQuoted)
                {
                    if(isAtEnd())
                    {
                        addToken(TokenType::ERROR, "Unterminated single quote");
                        return;
                    }

                    if(advance() == '\'')
                    {
                        state = QuoteState::Unquoted;
                    }
                }

                else
                {
                    if(isAtEnd())
                    {
                        addToken(TokenType::ERROR, "Unterminated double quote");
                        return;
                    }

                    const char next{advance()};
                    if(next == '"')
                    {
                        state = QuoteState::Unquoted;
                    }

                    else if(next == '\\')
                    {
                        if(isAtEnd())
                        {
                            addToken(TokenType::ERROR, "Trailing backslash");
                            return;
                        }

                        advance();
                    }
                }
            }

            if(!hasQuotesOrEscapes && (peek() == '>' || peek() == '<'))
            {
                const std::string_view lex{source.substr(start, current - start)};
                bool allDigits{true};

                for(const char ch: lex)
                {
                    if(ch < '0' || ch > '9')
                    {
                        allDigits = false;
                        break;
                    }
                }

                if(allDigits)
                {
                    addToken(TokenType::IO_NUMBER);
                    return;
                }
            }

            addToken(TokenType::WORD);
        }

        void scanToken()
        {
            char c{advance()};

            switch(c)
            {
                case ' ':
                case '\t':
                case '\r':
                case '\n':
                    return;

                case '|':
                    addToken(TokenType::PIPE);
                    break;

                case '&':
                    addToken(TokenType::AMPERSAND);
                    break;

                case '>':
                {
                    if(match('>'))
                        addToken(TokenType::DGREAT);

                    else
                        addToken(TokenType::GREAT);

                    break;
                }

                case '<':
                    addToken(TokenType::LESS);
                    break;

                default:
                    scanWord(c);
            }
        }

    public:

        explicit Scanner(std::string_view src) : source{src} {}

        std::vector<Token> scan()
        {
            while(!isAtEnd())
            {
                start = current;
                scanToken();
            }

            start = current;
            addToken(TokenType::END_OF_FILE);
            return tokens;
        }
    };
    
    std::vector<Token> scanTokens(std::string_view source)
    {
        return Scanner{source}.scan();
    }
}