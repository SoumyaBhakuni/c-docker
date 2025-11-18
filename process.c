// process.c (Final Version - All Fixes)

#define _GNU_SOURCE
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h> 
#include <string.h>
#include <errno.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdbool.h>
#include <fcntl.h> 

#include "process.h"

#define STACK_SIZE (1024 * 1024) 
#define BASE_IMAGE_PATH "./images/alpine"
#define CONTAINER_PATH "./containers"
#define LOG_DIR_PATH "/tmp/c-docker-logs" // <-- Fix 2: Log path

int pivot_root(const char* new_root, const char* put_old) {
    return syscall(SYS_pivot_root, new_root, put_old);
}

int child_function(void* arg) {
    ChildConfig* config = (ChildConfig*)arg;
    char** cmd_argv = config->argv;
    
    char pivot_root_path[256];
    char old_root_path[256];
    char container_id_str[32];
    
    char veth_guest[32];
    char ip_str[32];
    char host_pid_str[32]; 
    char cmd[256];
    
    // Read all 4 items from the pipe
    if (read(config->read_fd, veth_guest, 32) <= 0) {
        perror("read veth_guest from pipe"); return 1;
    }
    if (read(config->read_fd, ip_str, 32) <= 0) {
        perror("read ip_str from pipe"); return 1;
    }
    if (read(config->read_fd, host_pid_str, 32) <= 0) {
        perror("read host_pid_str from pipe"); return 1;
    }

    snprintf(container_id_str, sizeof(container_id_str), "%d", getpid()); // 1

    if (mount(NULL, "/", NULL, MS_PRIVATE | MS_REC, NULL) != 0) {
        perror("mount / private recursive");
        return 1;
    }

    printf("Inside container (PID: %d)\n", getpid());

    // Setup Filesystem (OverlayFS or Bind)
    if (config->use_overlay) {
        printf("Setting up OverlayFS...\n");
        char upper_dir[256], work_dir[256], merged_dir[256], mount_opts[512];
        char container_dir[256];
        snprintf(container_dir, sizeof(container_dir), "%s/%s", CONTAINER_PATH, container_id_str);
        snprintf(upper_dir, sizeof(upper_dir), "%s/upper", container_dir);
        snprintf(work_dir, sizeof(work_dir), "%s/work", container_dir);
        snprintf(merged_dir, sizeof(merged_dir), "%s/merged", container_dir);
        mkdir(container_dir, 0755); 
        mkdir(upper_dir, 0755);
        mkdir(work_dir, 0755);
        mkdir(merged_dir, 0755);
        snprintf(mount_opts, sizeof(mount_opts), "lowerdir=%s,upperdir=%s,workdir=%s",
                 BASE_IMAGE_PATH, upper_dir, work_dir);
        if (mount("overlay", merged_dir, "overlay", 0, mount_opts) != 0) {
            perror("mount overlayfs");
            return 1;
        }
        snprintf(pivot_root_path, sizeof(pivot_root_path), "%s", merged_dir);
    } else {
        printf("Using simple bind mount (no overlay)...\n");
        snprintf(pivot_root_path, sizeof(pivot_root_path), "%s", BASE_IMAGE_PATH);
        if (mount(pivot_root_path, pivot_root_path, "bind", MS_BIND | MS_REC, NULL) != 0) {
            perror("bind mount new root");
            return 1;
        }
    }

    // --- Fix 2: Mount host log dir into container's staging fs ---
    char log_guest_path[512];
    snprintf(log_guest_path, sizeof(log_guest_path), "%s%s", pivot_root_path, LOG_DIR_PATH);
    mkdir(log_guest_path, 0755); 
    if (mount(LOG_DIR_PATH, log_guest_path, "bind", MS_BIND | MS_REC, NULL) != 0) {
        perror("mount bind log dir");
    }
    // --- END FIX ---
    
    // Mount User's volume
    if (config->volume_host_path && config->volume_guest_path) {
        printf("Setting up volume mount: %s -> %s\n", config->volume_host_path, config->volume_guest_path);
        char full_guest_path[512];
        snprintf(full_guest_path, sizeof(full_guest_path), "%s%s", pivot_root_path, config->volume_guest_path);
        mkdir(full_guest_path, 0755); 
        if (mount(config->volume_host_path, full_guest_path, "bind", MS_BIND | MS_REC, NULL) != 0) {
            perror("mount bind volume");
            return 1;
        }
    }

    // Pivot Root
    snprintf(old_root_path, sizeof(old_root_path), "%s/.old_root", pivot_root_path);
    if (mkdir(old_root_path, 0755) != 0 && errno != EEXIST) {
        perror("mkdir .old_root");
        return 1;
    }
    if (pivot_root(pivot_root_path, old_root_path) != 0) {
        perror("pivot_root");
        return 1;
    }
    if (chdir("/") != 0) {
        perror("chdir to new root");
        return 1;
    }
    if (umount2("/.old_root", MNT_DETACH) != 0) {
        perror("umount .old_root");
        return 1;
    }
    if (rmdir("/.old_root") != 0) {
        perror("rmdir .old_root");
        return 1;
    }

    // Mount virtual filesystems
    if (sethostname("c-docker-01", 12) != 0) {
        perror("sethostname");
        return 1;
    }
    if (mount("proc", "/proc", "proc", 0, NULL) != 0) {
        perror("mount /proc");
        return 1;
    }
    umount2("/dev", MNT_DETACH); 
    if (mount("devtmpfs", "/dev", "devtmpfs", 0, NULL) != 0) {
        perror("mount /dev");
        return 1;
    }

    // Configure Network
    printf("Configuring network...\n");
    system("ip link set lo up");
    snprintf(cmd, 256, "ip link set %s name eth0", veth_guest); 
    if(system(cmd) != 0) { perror("ip link set name"); }
    char ip_addr_with_mask[32];
    snprintf(ip_addr_with_mask, 32, "%s/24", ip_str);
    snprintf(cmd, 256, "ip addr add %s dev eth0", ip_addr_with_mask);
    if(system(cmd) != 0) { perror("ip addr add"); }
    system("ip link set eth0 up");
    snprintf(cmd, 256, "ip route add default via 10.0.0.1");
    if(system(cmd) != 0) { perror("ip route add default"); }
    
    // Wait for parent 'go' signal
    printf("Setup complete. Waiting for parent to signal...\n");
    char buf;
    if (read(config->read_fd, &buf, 1) != 1) { 
        perror("read 'go' signal from pipe");
        return 1;
    }
    close(config->read_fd);
    
    // Redirect stdout/stderr to log file
    char log_path[256];
    // This path now correctly points to the mounted host directory
    snprintf(log_path, sizeof(log_path), "%s/%s.log", LOG_DIR_PATH, host_pid_str);
    
    int log_fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (log_fd < 0) {
        perror("open log file");
    } else {
        printf("Redirecting stdout/stderr to %s\n", log_path);
        dup2(log_fd, 1); // Redirect stdout
        dup2(log_fd, 2); // Redirect stderr
        close(log_fd);
        printf("--- Container Log Started ---\n");
    }
    
    // Execute the user's command
    printf("...Parent signaled. Executing command.\n");
    if (execvp(cmd_argv[0], cmd_argv) != 0) {
        perror("execvp");
        printf("Failed to execute: %s\n", cmd_argv[0]);
        return 1;
    }

    return 0;
}


pid_t spawn_child(ChildConfig* config) {
    void* child_stack = malloc(STACK_SIZE);
    if (!child_stack) {
        perror("malloc");
        return -1;
    }
    void* stack_top = child_stack + STACK_SIZE;
    int flags = CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS | SIGCHLD | CLONE_NEWNET;
    pid_t pid = clone(child_function, stack_top, flags, (void*)config);

    if (pid < 0) {
        perror("clone");
        free(child_stack);
        return -1;
    }
    return pid;
}