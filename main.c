// main.c

#include <stdio.h>
#include <stdlib.h> // <-- ADDED for system()
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <getopt.h>
#include <signal.h>
#include <stdbool.h> 

#include "process.h"
#include "cgroups.h"

// We'll use a static counter for IP addresses.
// 10.0.0.1 is the bridge, so we start at 2.
static int ip_counter = 1;

int main(int argc, char** argv) {
    CgroupLimits cgroup_limits = {0};
    bool use_overlay = false;
    int opt;

    static struct option long_options[] = {
        {"mem",       required_argument, 0, 'm'},
        {"cpu-quota", required_argument, 0, 'c'},
        {"overlay",   no_argument,       0, 'o'},
        {0, 0, 0, 0}
    };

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

    int pipe_fd[2];
    if (pipe(pipe_fd) != 0) {
        perror("pipe");
        return 1;
    }

    ChildConfig config = {
        .argv = cmd_argv,
        .read_fd = pipe_fd[0],
        .use_overlay = use_overlay
    };

    pid_t child_pid = spawn_child(&config);

    if (child_pid < 0) {
        fprintf(stderr, "Failed to spawn child process.\n");
        return 1;
    }

    printf("Spawned container with PID: %d\n", child_pid);
    close(pipe_fd[0]); 

    // --- NEW NETWORK SETUP (PARENT) ---
    printf("Setting up network for PID %d...\n", child_pid);
    
    char veth_host[32], veth_guest[32], cmd[256], ip_str[32];
    
    ip_counter++; // Increment IP for this container (starts at 2)
    snprintf(ip_str, 32, "10.0.0.%d", ip_counter);
    
    snprintf(veth_host, 32, "vh-%d", child_pid);   // <-- FIX: Shorter name (15 char limit)
    snprintf(veth_guest, 32, "vg-%d", child_pid);  // <-- FIX: Shorter name
    
    // 1. Create veth pair
    snprintf(cmd, 256, "ip link add %s type veth peer name %s", veth_host, veth_guest);
    if(system(cmd) != 0) { perror("ip link add"); return 1; }
    
    // 2. Attach host end to bridge
    snprintf(cmd, 256, "brctl addif c-docker0 %s", veth_host);
    if(system(cmd) != 0) { perror("brctl addif"); return 1; }
    
    // 3. Turn on host end
    snprintf(cmd, 256, "ip link set %s up", veth_host);
    if(system(cmd) != 0) { perror("ip link set host up"); return 1; }
    
    // 4. Move guest end into container
    snprintf(cmd, 256, "ip link set %s netns %d", veth_guest, child_pid);
    if(system(cmd) != 0) { perror("ip link set netns"); return 1; }
    
    // 5. Send guest interface name to child (we use 32 bytes for safety)
    if (write(pipe_fd[1], veth_guest, 32) == -1) {
        perror("write veth_guest to pipe"); return 1;
    }
    
    // 6. Send IP address to child (we use 32 bytes for safety)
    if (write(pipe_fd[1], ip_str, 32) == -1) {
        perror("write ip_str to pipe"); return 1;
    }
    // --- END NEW NETWORK SETUP ---


    if (cgroup_setup(child_pid, &cgroup_limits) != 0) {
        fprintf(stderr, "Failed to set up cgroups.\n");
        kill(child_pid, SIGKILL);
        return 1;
    }

    printf("Cgroups setup complete. Signaling child to continue.\n");
    if (write(pipe_fd[1], "1", 1) != 1) { // This is now the *third* write
        perror("write 'go' signal to pipe");
        kill(child_pid, SIGKILL);
        return 1;
    }
    close(pipe_fd[1]);

    int status;
    if (waitpid(child_pid, &status, 0) == -1) {
        perror("waitpid");
        cgroup_cleanup(child_pid);
        return 1;
    }

    cgroup_cleanup(child_pid);
    printf("Container process exited.\n");

    return 0;
}