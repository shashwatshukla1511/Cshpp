#include "ast.h"
#include <vector>
#include <iostream>
#include <cstdio>
#include <sys/types.h> 
#include <unistd.h>    
#include <sys/wait.h>  
#include <array>
#include <fcntl.h>

namespace mysh
{
    class Executor
    {
    
    private:

        bool applyRedirections(const std::vector<Redirection>& redirections)
        {   
            for(const auto& redir: redirections)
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

                const int target_fd{open(redir.target.c_str(), flags, 0644)}; //rw-r--r--
                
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


    public:

        void execute(const Pipeline& pipeline)
        {
            const std::vector<SimpleCommand>& commands{pipeline.commands};
            std::size_t N{commands.size()};
            std::vector<pid_t> pids;
            pids.reserve(N);

            int lastReadFds{-1};

            for(size_t i{}; i < N; ++i)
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

                //child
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

                    _exit(127); //127 -> command not found
                }   

                //parent    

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

            for(size_t i{}; i < pids.size(); ++i)
            {
                waitpid(pids[i], nullptr, 0);
            }
        }  
    };
}