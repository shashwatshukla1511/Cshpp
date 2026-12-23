#include "executor.h"
#include <array>
#include <cerrno>
#include <charconv>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <iostream>
#include <sstream>
#include <sys/types.h>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <sys/stat.h>
#include <cstring>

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
        
        auto isExecutableFile{[](const std::string& path) -> bool
        {
            struct stat st{};
            return stat(path.c_str(), &st) == 0 && 
                    S_ISREG(st.st_mode) && 
                    access(path.c_str(), X_OK) == 0;
        }};

        if(cmd.find('/') != std::string::npos)
        {
            if(isExecutableFile(cmd))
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

            if(isExecutableFile(candidate))
            {
                return candidate;
            }
        }

        return std::nullopt;
    }

    bool Executor::isBuiltin(std::string_view cmd) const
    {
        return (cmd == "exit" || cmd == "type" || cmd == "echo" || cmd == "cd" || cmd == "pwd");
    }

    int Executor::runBuiltin(const SimpleCommand& command, bool in_pipeline)
    {
        const auto& argv{command.argv};
        const std::string_view cmd{argv.front()};
        
        if(cmd == "exit")
        {
            if(argv.size() > 2)
            {
                std::cerr << "exit: too many arguments\n";
                return 1;
            }

            int code{last_status_};

            if(argv.size() == 2)
            {
                const std::string_view arg{argv[1]};
                long long parsed{};
                auto [ptr, ec]{std::from_chars(arg.data(), arg.data() + arg.size(), parsed)};

                if(arg.empty() || ec != std::errc{} || ptr != arg.data() + arg.size())
                {
                    std::cerr << "exit: " << arg << ": numeric argument required\n";
                    code = 2;
                }
                
                else
                {
                    code = static_cast<int>(static_cast<unsigned char>(parsed));
                }
            }

            if(!in_pipeline)
            {
                should_exit_ = true;
            }

            return code;
        }

        else if(cmd == "echo")
        {
            for(size_t i{1}; i < argv.size(); ++i)
            {
                if(i > 1)
                    std::cout << " ";

                std::cout << argv[i];
            }

            std::cout << '\n';
            return 0;
        }

        else if(cmd == "type")
        {
            int status{};

            for(size_t i{1}; i < argv.size(); ++i)
            {
                const std::string& target{argv[i]};

                if(isBuiltin(target))
                {
                    std::cout << target << " is a shell builtin\n";
                }

                else if(auto resolved{resolvePath(target)}; resolved != std::nullopt)
                {
                    std::cout << target << " is " << *resolved << "\n";
                }

                else
                {
                    std::cout << target << ": not found\n";
                    status = 1;
                }
            }

            return status;
        }

        else if(cmd == "pwd")
        {
            std::vector<char> buf(1024);

            while(getcwd(buf.data(), buf.size()) == nullptr)
            {
                if(errno == ERANGE)
                {
                    buf.resize(buf.size() * 2);
                    continue;
                }

                perror("pwd");
                return 1;
            }

            std::cout << buf.data() << '\n';
            return 0;
        }

        else if(cmd == "cd")
        {
            if(argv.size() > 2)
            {
                std::cerr << "cd: too many arguments\n";
                return 1;
            }

            std::string target{};

            if(argv.size() == 1 || argv[1] == "~")
            {
                const char* home{std::getenv("HOME")};

                if(!home || home[0] == '\0')
                {
                    std::cerr << "cd: HOME not set\n";
                    return 1;
                }

                target = home;
            }

            else if(argv[1].starts_with("~/"))
            {
                const char* home{std::getenv("HOME")};

                if(!home || home[0] == '\0')
                {
                    std::cerr << "cd: HOME not set\n";
                    return 1;
                }

                target = std::string{home} + argv[1].substr(1);
            }

            else
            {
                target = argv[1];
            }

            if(chdir(target.c_str()) != 0)
            {
                std::cerr << "cd: " << target << ": " << std::strerror(errno) << '\n';
                return 1;
            }

            return 0;
        }

        return 1;
    }

    void Executor::runSingleBuiltin(const SimpleCommand& command)
    {
        std::vector<std::pair<int,int>> saved_fds{};
        saved_fds.reserve(command.redirections.size());

        auto has_saved_fd{[&](int fd) -> bool
        {
            for(const auto& [orig_fd, saved_fd] : saved_fds)
            {
                if(orig_fd == fd)
                {
                    return true;
                }
            }

            return false;
        }};

        bool save_ok{true};

        for(const auto& redir : command.redirections)
        {
            if(has_saved_fd(redir.fd))
            {
                continue;
            }

            const int saved{dup(redir.fd)};

            if(saved == -1)
            {
                //bad file descriptor 3>
                if(errno == EBADF)
                {
                    saved_fds.emplace_back(redir.fd, -1);
                    continue;
                }

                perror("dup");
                save_ok = false;
                break;
            }

            saved_fds.emplace_back(redir.fd, saved);
        }

        auto restore_fds{[&]() -> void
        { 
            std::cout << std::flush;
            std::cerr << std::flush;

            for(auto it{saved_fds.rbegin()}; it != saved_fds.rend(); ++it)
            {
                const auto [orig_fd, saved_fd]{*it};

                if(saved_fd == -1)
                {
                    close(orig_fd);
                }

                else
                {
                    dup2(saved_fd, orig_fd);
                    close(saved_fd);
                }
            }
        }};

        if(!save_ok)
        {
            restore_fds();
            last_status_ = 1;
            return;
        }

        std::cout << std::flush;
        std::cerr << std::flush;

        if(!applyRedirections(command.redirections))
        {
            restore_fds();
            last_status_ = 1;
            return;
        }

        last_status_ = runBuiltin(command, false);
        restore_fds();
    }

    void Executor::execute(const Pipeline& pipeline)
    {
        const std::vector<SimpleCommand>& commands{pipeline.commands};

        if(commands.empty())
        {
            return;
        }

        const std::size_t N{commands.size()};

        if(!pipeline.background && N == 1 && !commands[0].argv.empty() && isBuiltin(commands[0].argv.front()))
        {
            runSingleBuiltin(commands[0]);
            return;
        }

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

                if(pipeline.background && i == 0)
                {
                    const int dev_null{open("/dev/null", O_RDONLY)};

                    if(dev_null == 0)
                    {
                        perror("/dev/null");
                        _exit(1);
                    }

                    if(dev_null != STDIN_FILENO)
                    {
                        dup2(dev_null, STDIN_FILENO);
                        close(dev_null);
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

                //builtin command case
                if(isBuiltin(commands[i].argv.front()))
                {
                    const int status{runBuiltin(commands[i], true)};
                    std::cout << std::flush;
                    std::cerr << std::flush;
                    _exit(status);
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

        if(pipeline.background)
        {
            if(!pids.empty())
            {
                std::cout << "[bg] " << pids.back() << '\n';
            }

            if(pids.size() == N)
                last_status_ = 0;

            else
                last_status_ = 1;
            
            return;
        }

        int last_wait_status{};
        bool got_last_status{false};

        for(std::size_t i{}; i < pids.size(); ++i)
        {
            int status{};

            if(waitpid(pids[i], &status, 0) > 0 && i + 1 == N)
            {
                last_wait_status = status;
                got_last_status = true;
            }
        }

        if(got_last_status)
        {
            if(WIFEXITED(last_wait_status))
            {
                last_status_ = WEXITSTATUS(last_wait_status);
            }

            else if(WIFSIGNALED(last_wait_status))
            {
                last_status_ = 128 + WTERMSIG(last_wait_status);
            }
        }

        else if(pids.size() < N)
        {
            last_status_ = 1;
        }
    }

    bool Executor::shouldExit() const
    {
        return should_exit_;
    }

    int Executor::lastStatus() const
    {
        return last_status_;
    }
}
