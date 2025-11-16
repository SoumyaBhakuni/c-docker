// process.c

#define _GNU_SOURCE
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h> // <-- ADDED for system()
#include <string.h>
#include <errno.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdbool.h>

#include "process.h"

#define STACK_SIZE (1024 * 1024) 
#define BASE_IMAGE_PATH "./images/alpine"
#define CONTAINER_PATH "./containers"

int pivot_root(const char* new_root, const char* put_old) {
    return syscall(SYS_pivot_root, new_root, put_old);
}

int child_function(void* arg) {
    ChildConfig* config = (ChildConfig*)arg;
    char** cmd_argv = config->argv;
    
    char pivot_root_path[256];
    char old_root_path[256];
    char container_id_str[32];
    
    // --- NEW NETWORK VARS ---
    char veth_guest[32];
    char ip_str[32];
    char cmd[256];
    
    // --- NEW: READ NETWORK INFO FIRST ---
    // Read the guest interface name from the pipe
    if (read(config->read_fd, veth_guest, 32) <= 0) {
        perror("read veth_guest from pipe"); return 1;
    }
    // Read the IP address from the pipe
    if (read(config->read_fd, ip_str, 32) <= 0) {
        perror("read ip_str from pipe"); return 1;
    }
    // --- END NEW ---

    snprintf(container_id_str, sizeof(container_id_str), "%d", getpid()); // getpid() is 1

    // 1. Make mount namespace private
    if (mount(NULL, "/", NULL, MS_PRIVATE | MS_REC, NULL) != 0) {
        perror("mount / private recursive");
        return 1;
    }

    printf("Inside container (PID: %d)\n", getpid());

    // 2. Setup Filesystem (Step 3: OverlayFS or Step 1: Bind)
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
    
    // 3. Create .old_root directory
    snprintf(old_root_path, sizeof(old_root_path), "%s/.old_root", pivot_root_path);
    if (mkdir(old_root_path, 0755) != 0 && errno != EEXIST) {
        perror("mkdir .old_root");
        return 1;
    }

    // 4. Pivot Root!
    if (pivot_root(pivot_root_path, old_root_path) != 0) {
        perror("pivot_root");
        return 1;
    }

    // 5. Change to the new root
    if (chdir("/") != 0) {
        perror("chdir to new root");
        return 1;
    }

    // 6. Unmount the old root
    if (umount2("/.old_root", MNT_DETACH) != 0) {
        perror("umount .old_root");
        return 1;
    }
    
    // 7. Remove the temporary directory
    if (rmdir("/.old_root") != 0) {
        perror("rmdir .old_root");
        return 1;
    }

    // 8. Set Hostname
    if (sethostname("c-docker-01", 12) != 0) {
        perror("sethostname");
        return 1;
    }

    // 9. Mount /proc
    if (mount("proc", "/proc", "proc", 0, NULL) != 0) {
        perror("mount /proc");
        return 1;
    }
    
    // 10. Force unmount "ghost" /dev and mount our own
    umount2("/dev", MNT_DETACH); 
    if (mount("devtmpfs", "/dev", "devtmpfs", 0, NULL) != 0) {
        perror("mount /dev");
        return 1;
    }

    // --- NEW: CONFIGURE NETWORK (CHILD) ---
    // This happens *after* mounts but *before* waiting for the 'go' signal
    printf("Configuring network...\n");
    const char* gateway = "10.0.0.1";

    // 1. Bring up loopback interface
    if(system("ip link set lo up") != 0) { perror("ip link set lo up"); }
    
    // 2. Rename guest interface to 'eth0'
    snprintf(cmd, 256, "ip link set %s name eth0", veth_guest); // veth_guest is "vg-..."
    if(system(cmd) != 0) { perror("ip link set name"); }
    
    // 3. Assign IP address (e.g., "10.0.0.2/24")
    char ip_addr_with_mask[32];
    snprintf(ip_addr_with_mask, 32, "%s/24", ip_str);
    snprintf(cmd, 256, "ip addr add %s dev eth0", ip_addr_with_mask);
    if(system(cmd) != 0) { perror("ip addr add"); }
    
    // 4. Turn on 'eth0'
    if(system("ip link set eth0 up") != 0) { perror("ip link set eth0 up"); }
    
    // 5. Set default gateway
    snprintf(cmd, 256, "ip route add default via %s", gateway);
    if(system(cmd) != 0) { perror("ip route add default"); }
    // --- END NEW ---
    
    // --- Wait for parent 'go' signal (this is now the *third* read) ---
    printf("Setup complete. Waiting for parent to signal...\n");
    char buf;
    if (read(config->read_fd, &buf, 1) != 1) { 
        perror("read 'go' signal from pipe");
        return 1;
    }
    close(config->read_fd);
    printf("...Parent signaled. Executing command.\n");
    
    // 11. Execute the user's command
    if (execvp(cmd_argv[0], cmd_argv) != 0) {
        perror("execvp");
        return 1;
    }

    return 0;
}


/**
 * spawn_child - Sets up and spawns the container process.
 * config: The pointer to the ChildConfig struct
 */
pid_t spawn_child(ChildConfig* config) {
    void* child_stack = malloc(STACK_SIZE);
    if (!child_stack) {
        perror("malloc");
        return -1;
    }
    void* stack_top = child_stack + STACK_SIZE;

    // --- NEW: Added CLONE_NEWNET ---
    int flags = CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS | SIGCHLD | CLONE_NEWNET;

    // Pass the config struct as the argument to child_function
    pid_t pid = clone(child_function, stack_top, flags, (void*)config);

    if (pid < 0) {
        perror("clone");
        free(child_stack);
        return -1;
    }

    return pid;
}