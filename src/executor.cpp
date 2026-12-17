#include "executor.h"
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <sstream>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace mysh
{
    bool Executor::applyRedirections(const std::vector<Redirection>& redirections)
    {
        for(const auto& redir : redirections)
        {
            int flags{};

            if(redir.type == RedirectType::Read)
            {
                flags = O_RDONLY;
            }
            else if(redir.type == RedirectType::Append)
            {
                flags = O_WRONLY | O_CREAT | O_APPEND;
            }
            else
            {
                flags = O_WRONLY | O_CREAT | O_TRUNC;
            }

            const int target_fd{open(redir.target.c_str(), flags, 0644)};

            if(target_fd == -1)
            {
                perror(redir.target.c_str());
                return false;
            }

            if(target_fd != redir.fd)
            {
                dup2(target_fd, redir.fd);
                close(target_fd);
            }
        }

        return true;
    }

    std::optional<std::string> Executor::resolvePath(const std::string& cmd) const
    {
        if(cmd.empty())
        {
            return std::nullopt;
        }

        if(cmd.find('/') != std::string::npos)
        {
            if(access(cmd.c_str(), X_OK) == 0)
            {
                return cmd;
            }

            return std::nullopt;
        }

        const char* path_env{std::getenv("PATH")};

        if(!path_env)
        {
            return std::nullopt;
        }

        std::stringstream ss{path_env};
        std::string dir{};

        while(std::getline(ss, dir, ':'))
        {
            if(dir.empty())
            {
                continue;
            }

            std::string candidate{dir + "/" + cmd};
            if(access(candidate.c_str(), X_OK) == 0)
            {
                return candidate;
            }
        }

        return std::nullopt;
    }

    void Executor::execute(const Pipeline& pipeline)
    {
        const std::vector<SimpleCommand>& commands{pipeline.commands};
        std::size_t N{commands.size()};
        std::vector<pid_t> pids{};
        pids.reserve(N);

        int lastReadFds{-1};

        for(std::size_t i{}; i < N; ++i)
        {
            std::cout << std::flush;
            std::array<int, 2> pipefds{};

            if(i < N - 1)
            {
                if(pipe(pipefds.data()) == -1)
                {
                    perror("pipe");

                    if(lastReadFds != -1)
                    {
                        close(lastReadFds);
                    }

                    break;
                }
            }

            const auto current_pid{fork()};

            if(current_pid < 0)
            {
                perror("fork");

                if(lastReadFds != -1)
                {
                    close(lastReadFds);
                }

                if(i < N - 1)
                {
                    close(pipefds[0]);
                    close(pipefds[1]);
                }

                break;
            }

            // child
            if(current_pid == 0)
            {
                if(lastReadFds != -1)
                {
                    if(lastReadFds != STDIN_FILENO)
                    {
                        dup2(lastReadFds, STDIN_FILENO);
                        close(lastReadFds);
                    }
                }

                if(i < N - 1)
                {
                    close(pipefds[0]);

                    if(pipefds[1] != STDOUT_FILENO)
                    {
                        dup2(pipefds[1], STDOUT_FILENO);
                        close(pipefds[1]);
                    }
                }

                if(!applyRedirections(commands[i].redirections))
                {
                    _exit(1);
                }

                if(commands[i].argv.empty())
                {
                    _exit(0);
                }

                auto resolved{resolvePath(commands[i].argv.front())};

                if(!resolved)
                {
                    std::cerr << commands[i].argv.front() << ": command not found\n";
                    _exit(127);
                }

                std::vector<char*> c_argv{};
                c_argv.reserve(commands[i].argv.size() + 1);

                for(const auto& arg : commands[i].argv)
                {
                    c_argv.push_back(const_cast<char*>(arg.c_str()));
                }

                c_argv.push_back(nullptr);

                execv(resolved->c_str(), c_argv.data());
                perror(commands[i].argv[0].c_str());
                _exit(126);
            }

            // parent
            if(lastReadFds != -1)
            {
                close(lastReadFds);
            }

            if(i < N - 1)
            {
                close(pipefds[1]);
                lastReadFds = pipefds[0];
            }

            pids.push_back(current_pid);
        }

        for(std::size_t i{}; i < pids.size(); ++i)
        {
            waitpid(pids[i], nullptr, 0);
        }
    }
}
