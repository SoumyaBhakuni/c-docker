// main.c (Final Version - All Fixes)

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#include <stdbool.h> 
#include <sys/types.h>
#include <sys/socket.h> 
#include <sys/un.h>     
#include <sys/stat.h> 
#include <errno.h>      // <-- Fix 1: For errno/EEXIST

#include "process.h"
#include "cgroups.h"

#define SOCKET_PATH "/tmp/cdocker.sock"
#define LOG_DIR_PATH "/tmp/c-docker-logs" // <-- Fix 2: Log path
#define MAX_CLIENTS 5
#define BUFFER_SIZE 1024

static int ip_counter = 1;

void handle_sigchld(int sig) {
    (void)sig; 
    while (waitpid(-1, NULL, WNOHANG) > 0);
}


char** parse_command(char* buffer, ChildConfig* config, CgroupLimits* limits) {
    char** argv = malloc(sizeof(char*) * 64);
    int argc = 0;
    
    char* token = strtok(buffer, " \n");
    while (token != NULL) {
        if (strcmp(token, "run") == 0) {
            // skip
        } else if (strcmp(token, "--mem") == 0) {
            token = strtok(NULL, " \n"); 
            if (token) limits->memory_limit = strdup(token);
        } else if (strcmp(token, "--cpu-quota") == 0) {
            token = strtok(NULL, " \n");
            if (token) limits->cpu_quota = strdup(token);
        } else if (strcmp(token, "--overlay") == 0) {
            config->use_overlay = true;
        } else if (strcmp(token, "--volume") == 0 || strcmp(token, "-v") == 0) {
            token = strtok(NULL, " \n");
            if (token) {
                char* colon = strchr(token, ':');
                if (colon) {
                    *colon = '\0'; 
                    config->volume_host_path = strdup(token);
                    config->volume_guest_path = strdup(colon + 1);
                }
            }
        } else {
            argv[argc++] = strdup(token);
            if (strcmp(token, "/bin/sh") == 0) {
                token = strtok(NULL, " \n"); 
                if (token && strcmp(token, "-c") == 0) {
                    argv[argc++] = strdup(token); 
                    token = strtok(NULL, "\n"); 
                    if (token) {
                        while (*token == ' ') token++; 
                        if (*token == '"') token++;     
                        char* end = token + strlen(token) - 1;
                        while (end > token && (*end == ' ' || *end == '"')) {
                            *end = '\0';
                            end--;
                        }
                        argv[argc++] = strdup(token); 
                    }
                    break; 
                }
            }
            while ((token = strtok(NULL, " \n")) != NULL) {
                argv[argc++] = strdup(token);
            }
            break; 
        }
        
        if (token) { 
            token = strtok(NULL, " \n");
        }
    }
    
    argv[argc] = NULL;
    config->argv = argv;
    return argv;
}

int launch_container_logic(int client_fd, ChildConfig* config, CgroupLimits* limits) {
    
    if (config->argv[0] == NULL) {
        fprintf(stderr, "No command specified by client.\n");
        return 1;
    }
    printf("Executing command with argv:\n");
    for (int i = 0; config->argv[i] != NULL; i++) {
        printf("  argv[%d]: %s\n", i, config->argv[i]);
    }

    int pipe_fd[2];
    if (pipe(pipe_fd) != 0) {
        perror("pipe");
        return 1;
    }
    
    config->read_fd = pipe_fd[0];
    pid_t child_pid = spawn_child(config);

    if (child_pid < 0) {
        fprintf(stderr, "Failed to spawn child process.\n");
        return 1;
    }

    printf("Spawned container with PID: %d\n", child_pid);
    close(pipe_fd[0]); 

    // --- NETWORK SETUP (PARENT) ---
    printf("Setting up network for PID %d...\n", child_pid);
    char veth_host[32], veth_guest[32], cmd[256], ip_str[32];
    ip_counter++; 
    snprintf(ip_str, 32, "10.0.0.%d", ip_counter);
    snprintf(veth_host, 32, "vh-%d", child_pid);
    snprintf(veth_guest, 32, "vg-%d", child_pid);
    snprintf(cmd, 256, "ip link add %s type veth peer name %s", veth_host, veth_guest);
    if(system(cmd) != 0) { perror("ip link add"); return 1; }
    snprintf(cmd, 256, "brctl addif c-docker0 %s", veth_host);
    if(system(cmd) != 0) { perror("brctl addif"); return 1; }
    snprintf(cmd, 256, "ip link set %s up", veth_host);
    if(system(cmd) != 0) { perror("ip link set host up"); return 1; }
    snprintf(cmd, 256, "ip link set %s netns %d", veth_guest, child_pid);
    if(system(cmd) != 0) { perror("ip link set netns"); return 1; }
    
    // --- PIPE WRITES (TOTAL OF 4) ---
    if (write(pipe_fd[1], veth_guest, 32) == -1) {
        perror("write veth_guest to pipe"); return 1;
    }
    if (write(pipe_fd[1], ip_str, 32) == -1) {
        perror("write ip_str to pipe"); return 1;
    }
    char pid_str[32];
    snprintf(pid_str, 32, "%d", child_pid);
    if (write(pipe_fd[1], pid_str, 32) == -1) {
        perror("write pid_str to pipe"); return 1;
    }

    // --- CGROUP SETUP ---
    if (cgroup_setup(child_pid, limits) != 0) {
        fprintf(stderr, "Failed to set up cgroups.\n");
        kill(child_pid, SIGKILL);
        return 1;
    }

    printf("Cgroups setup complete. Signaling child to continue.\n");
    if (write(pipe_fd[1], "1", 1) != 1) { 
        perror("write 'go' signal to pipe");
        kill(child_pid, SIGKILL);
        return 1;
    }
    close(pipe_fd[1]);

    char response[64];
    snprintf(response, 64, "%d,%s", child_pid, ip_str); 
    if (write(client_fd, response, strlen(response)) < 0) {
        perror("write pid to client");
    }
    
    return 0;
}


void handle_client(int client_fd) {
    char buffer[BUFFER_SIZE];
    memset(buffer, 0, BUFFER_SIZE);

    ssize_t n = read(client_fd, buffer, BUFFER_SIZE - 1);
    if (n <= 0) {
        if (n < 0) perror("read");
        close(client_fd);
        return;
    }
    printf("Received command: %s", buffer);

    ChildConfig config = {0};
    CgroupLimits limits = {0};
    char** argv = parse_command(buffer, &config, &limits);
    launch_container_logic(client_fd, &config, &limits);

    if (limits.memory_limit) free((void*)limits.memory_limit);
    if (limits.cpu_quota) free((void*)limits.cpu_quota);
    if (config.volume_host_path) free((void*)config.volume_host_path);
    if (config.volume_guest_path) free((void*)config.volume_guest_path);
    for (int i = 0; argv[i] != NULL; i++) {
        free(argv[i]);
    }
    free(argv);

    close(client_fd);
}


int main(void) { 
    
    // --- Fix 2: Create host log dir on startup ---
    if (mkdir(LOG_DIR_PATH, 0777) != 0 && errno != EEXIST) {
        perror("mkdir host log dir");
    }
    if (chmod(LOG_DIR_PATH, 0777) < 0) {
        perror("chmod host log dir");
    }
    // --- END FIX ---
    
    struct sigaction sa = {0};
    sa.sa_handler = handle_sigchld;
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    if (sigaction(SIGCHLD, &sa, 0) == -1) {
        perror("sigaction");
        return 1;
    }

    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    unlink(SOCKET_PATH);
    if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        return 1;
    }

    if (listen(server_fd, MAX_CLIENTS) < 0) {
        perror("listen");
        return 1;
    }
    
    if (chmod(SOCKET_PATH, 0777) < 0) {
        perror("chmod socket");
        return 1;
    }

    printf("c-docker-d daemon listening on %s\n", SOCKET_PATH);

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            perror("accept");
            continue; 
        }
        printf("Client connected.\n");
        handle_client(client_fd);
        printf("Client disconnected.\n");
    }

    close(server_fd);
    unlink(SOCKET_PATH);
    return 0;
}