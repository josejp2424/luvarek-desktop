// SPDX-License-Identifier: GPL-3.0-or-later
// luvarek-monitor-helper: the one privileged action of the Processes tab that is not a
// disk reading. Runs as root through pkexec/gksu/sudo.
//
//   luvarek-monitor-helper kill TERM|KILL PID
//
// Only those two signals, only numeric PIDs above 1, nothing else.
#include <signal.h>
#include <sys/types.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

int main(int argc, char **argv)
{
    if (argc != 4 || std::string(argv[1]) != "kill")
    {
        std::fprintf(stderr, "usage: luvarek-monitor-helper kill TERM|KILL PID\n");
        return 2;
    }
    std::string sig = argv[2], pid = argv[3];
    int signo = sig == "TERM" ? SIGTERM : sig == "KILL" ? SIGKILL : 0;
    if (!signo)
    {
        std::fprintf(stderr, "signal not allowed: %s\n", argv[2]);
        return 2;
    }
    if (pid.empty() || pid.size() > 10 || pid.find_first_not_of("0123456789") != std::string::npos)
    {
        std::fprintf(stderr, "invalid pid: %s\n", argv[3]);
        return 2;
    }
    long long n = std::stoll(pid);
    if (n <= 1 || n > 4194304)
    {
        std::fprintf(stderr, "not allowed on pid %s\n", argv[3]);
        return 2;
    }
    if (kill(pid_t(n), signo) != 0)
    {
        std::fprintf(stderr, "%s\n", std::strerror(errno));
        return 1;
    }
    return 0;
}
