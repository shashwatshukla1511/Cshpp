#include "ast.h"
#include <vector>
#include <iostream>
#include <sys/types.h> 
#include <unistd.h>    
#include <sys/wait.h>  

namespace mysh
{
    class Executor
    {
        
    };

    void execute(const Pipeline& pipeline)
    {
        const std::vector<SimpleCommand>& argv{pipeline.commands};
        std::size_t N{argv.size()};
        std::vector<pid_t> pids(N);

        int lastReadFds{-1};

        for(size_t i{}; i < N; ++i)
        {
            std::cout << std::flush;
            std::array<int, 2> pipefds{};

            if(i < N - 1)
            {
                if(pipe(pipefds.data()) == -1)
                {
                    perror("pipe initialisation failed");
                    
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
                perror("fork failed");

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

            pids[i] = current_pid;
        }   
    }
}