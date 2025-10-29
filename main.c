// main.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <getopt.h>
#include <signal.h>  // <-- THE FIX IS HERE
#include <stdbool.h> // Includes bool

#include "process.h"
#include "cgroups.h"

int main(int argc, char** argv) {
    CgroupLimits cgroup_limits = {0};
    bool use_overlay = false;
    int opt;

    // Defines all our arguments for all 3 steps
    static struct option long_options[] = {
        {"mem",       required_argument, 0, 'm'}, // Step 2
        {"cpu-quota", required_argument, 0, 'c'}, // Step 2
        {"overlay",   no_argument,       0, 'o'}, // Step 3
        {0, 0, 0, 0}
    };

    // Parse options
    while ((opt = getopt_long(argc, argv, "m:c:o", long_options, NULL)) != -1) {
        switch (opt) {
            case 'm':
                cgroup_limits.memory_limit = optarg;
                break;
            case 'c':
                cgroup_limits.cpu_quota = optarg;
                break;
            case 'o':
                use_overlay = true;
                break;
            default:
                fprintf(stderr, "Usage: %s run [--overlay] [--mem <limit>] [--cpu-quota <quota>] <command>\n", argv[0]);
                return 1;
        }
    }

    if (optind >= argc || strcmp(argv[optind], "run") != 0) {
        fprintf(stderr, "Usage: %s run [--overlay] [--mem <limit>] [--cpu-quota <quota>] <command>\n", argv[0]);
        return 1;
    }

    char** cmd_argv = &argv[optind + 1];
    if (cmd_argv[0] == NULL) {
        fprintf(stderr, "No command specified.\n");
        return 1;
    }

    // Pipe for synchronization
    int pipe_fd[2];
    if (pipe(pipe_fd) != 0) {
        perror("pipe");
        return 1;
    }

    // Pass all config to the child
    ChildConfig config = {
        .argv = cmd_argv,
        .read_fd = pipe_fd[0],
        .use_overlay = use_overlay // Pass the Step 3 flag
    };

    pid_t child_pid = spawn_child(&config);

    if (child_pid < 0) {
        fprintf(stderr, "Failed to spawn child process.\n");
        return 1;
    }

    printf("Spawned container with PID: %d\n", child_pid);
    close(pipe_fd[0]); // Close child's read-end in parent

    // Cgroup Setup (Step 2)
    if (cgroup_setup(child_pid, &cgroup_limits) != 0) {
        fprintf(stderr, "Failed to set up cgroups.\n");
        kill(child_pid, SIGKILL);
        return 1;
    }

    // Signal child to continue
    printf("Cgroups setup complete. Signaling child to continue.\n");
    if (write(pipe_fd[1], "1", 1) != 1) {
        perror("write to pipe");
        kill(child_pid, SIGKILL);
        return 1;
    }
    close(pipe_fd[1]);

    // Wait for child to exit
    int status;
    if (waitpid(child_pid, &status, 0) == -1) {
        perror("waitpid");
        cgroup_cleanup(child_pid);
        return 1;
    }

    // Cleanup Cgroups
    cgroup_cleanup(child_pid);
    
    // We leave the overlay directories in ./containers/ for inspection
    // A real runtime would delete ./containers/<pid> here.
    
    printf("Container process exited.\n");

    return 0;
}