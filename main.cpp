#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <cstdio>

int main(int argc, char* argv[]) {
    pid_t ch_pid = fork();

    if (ch_pid == -1) {
        perror("fork");
        return 1;
    }

    if (ch_pid == 0) {
        // tell parent to trace child
        if (ptrace(PTRACE_TRACEME, 0, nullptr, nullptr) == -1) {
            perror("ptrace");
            _exit(1);
        }

        char *args[] = {(char *) "./short-loop", nullptr};
        execvp(args[0], args);

        perror("execvp");
        _exit(1);
    } else {
        int status;
        struct user_regs_struct regs;
        long page_size = sysconf(_SC_PAGESIZE);

        // wait for child
        if (waitpid(ch_pid, &status, 0) == -1) {
            perror("waitpid");
            return 1;
        }

        while (WIFSTOPPED(status)) {

            // get registers
            if (ptrace(PTRACE_GETREGS, ch_pid, nullptr, &regs) == -1) {
                perror("GETREGS");
                return 1;
            }

            // get page number from address
            unsigned long long page_num = regs.rip / page_size;

            std::cout << std::hex << regs.rip;
            std::cout << " Page: " << std::dec << page_num << std::endl;

            // go to next instruction
            if (ptrace(PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr) == -1) {
                perror("SINGLESTEP");
                return 1;
            }

            if (waitpid(ch_pid, &status, 0) == -1) {
                perror("waitpid");
                return 1;
            }
        }

        std::cout << "From Parent" << std::endl;
    }

    return 0;
}

