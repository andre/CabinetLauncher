#include "target.hpp"

#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

bool Target::start(const Config& config) {
    if (config.command.empty()) {
        std::fprintf(stderr, "launch: no command configured\n");
        return false;
    }
    for (const std::string& command : config.before) {
        if (std::system(command.c_str()) != 0) {
            std::fprintf(stderr, "launch: \"%s\" failed; continuing\n", command.c_str());
        }
    }

    const pid_t pid = fork();
    if (pid < 0) {
        std::perror("launch: fork");
        return false;
    }
    if (pid == 0) {
        setpgid(0, 0);
        prctl(PR_SET_PDEATHSIG, SIGTERM);  // do not outlive a crashed launcher
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        for (const auto& [name, value] : config.environment) {
            setenv(name.c_str(), value.c_str(), 1);
        }
        if (!config.workingDir.empty() && chdir(config.workingDir.c_str()) != 0) {
            std::perror("launch: working_dir");
            _exit(127);
        }
        execl("/bin/sh", "sh", "-c", config.command.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    setpgid(pid, pid);  // also here, so the group exists before we return
    pid_ = pid;
    std::fprintf(stderr, "launch: started \"%s\" (pid %d)\n", config.command.c_str(), pid);
    return true;
}

bool Target::running() {
    if (pid_ < 0) return false;
    int status = 0;
    const pid_t result = waitpid(pid_, &status, WNOHANG);
    if (result == 0) return true;
    if (result == pid_ && WIFSIGNALED(status)) {
        std::fprintf(stderr, "launch: ended by signal %d (%s)\n", WTERMSIG(status),
                     strsignal(WTERMSIG(status)));
    } else if (result == pid_) {
        std::fprintf(stderr, "launch: exited with status %d\n", WEXITSTATUS(status));
    }
    pid_ = -1;
    return false;
}

void Target::stop() {
    if (!running()) return;
    const pid_t group = pid_;
    kill(-group, SIGTERM);
    for (int i = 0; i < 40 && running(); ++i) usleep(50000);
    if (running()) {
        std::fprintf(stderr, "launch: did not stop; killing\n");
        kill(-group, SIGKILL);
        waitpid(pid_, nullptr, 0);
        pid_ = -1;
    }
}
