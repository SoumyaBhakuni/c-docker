// cgroups.c

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h> // For mkdir
#include <unistd.h>
#include <fcntl.h>    // For open
#include <errno.h>

#include "cgroups.h"

#define CGROUP_BASE "/sys/fs/cgroup"
#define PARENT_CGROUP "c-docker" // Our parent cgroup name

// Helper function to write a string to a file
static int write_to_file(const char* path, const char* content) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) {
        perror("open (write_to_file)");
        fprintf(stderr, "Failed to open: %s\n", path);
        return -1;
    }
    if (write(fd, content, strlen(content)) < 0) {
        perror("write (write_to_file)");
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

// Helper function to create the parent dir (e.g., .../memory/c-docker)
static int create_parent_cgroup_dir(const char* controller) {
    char full_path[256];
    snprintf(full_path, sizeof(full_path), "%s/%s/%s", CGROUP_BASE, controller, PARENT_CGROUP);
    if (mkdir(full_path, 0755) != 0 && errno != EEXIST) {
        perror("mkdir parent");
        fprintf(stderr, "Failed to create dir: %s\n", full_path);
        return -1;
    }
    return 0;
}

// Helper function to create the child dir (e.g., .../c-docker/12345)
static int create_child_cgroup_dir(const char* controller, const char* path) {
    char full_path[256];
    snprintf(full_path, sizeof(full_path), "%s/%s/%s/%s", CGROUP_BASE, controller, PARENT_CGROUP, path);
    if (mkdir(full_path, 0755) != 0 && errno != EEXIST) {
        perror("mkdir child");
        fprintf(stderr, "Failed to create dir: %s\n", full_path);
        return -1;
    }
    return 0;
}

/**
 * cgroup_setup - v1 setup function
 */
int cgroup_setup(pid_t child_pid, CgroupLimits* limits) {
    char child_path[128]; // This will just be the PID, e.g., "16696"
    snprintf(child_path, sizeof(child_path), "%d", child_pid);
    char tasks_path[256];
    char limit_path[256];

    // --- 1. Memory Cgroup ---
    if (create_parent_cgroup_dir("memory") != 0) return -1;
    if (create_child_cgroup_dir("memory", child_path) != 0) return -1;
    
    if (limits->memory_limit) {
        // Set RAM limit
        snprintf(limit_path, sizeof(limit_path), "%s/memory/%s/%s/memory.limit_in_bytes", CGROUP_BASE, PARENT_CGROUP, child_path);
        if (write_to_file(limit_path, limits->memory_limit) != 0) {
            fprintf(stderr, "Failed to set memory limit\n");
            return -1;
        }
        
        // *** THE FINAL FIX ***
        // Set RAM + Swap limit. This forces the OOM Killer to activate.
        snprintf(limit_path, sizeof(limit_path), "%s/memory/%s/%s/memory.memsw.limit_in_bytes", CGROUP_BASE, PARENT_CGROUP, child_path);
        if (write_to_file(limit_path, limits->memory_limit) != 0) {
            // This is not fatal, as some systems don't have swap enabled
            fprintf(stderr, "Warning: Failed to set memory.memsw.limit_in_bytes.\n");
        }
    }

    // Add process to the cgroup
    snprintf(tasks_path, sizeof(tasks_path), "%s/memory/%s/%s/tasks", CGROUP_BASE, PARENT_CGROUP, child_path);
    if (write_to_file(tasks_path, child_path) != 0) {
        fprintf(stderr, "Failed to add process to memory cgroup\n");
        return -1;
    }

    // --- 2. CPU Cgroup (THE FIX IS HERE) ---
    // Your system uses "cpu,cpuacct"
    if (create_parent_cgroup_dir("cpu,cpuacct") != 0) return -1;
    if (create_child_cgroup_dir("cpu,cpuacct", child_path) != 0) return -1;

    if (limits->cpu_quota) {
        snprintf(limit_path, sizeof(limit_path), "%s/cpu,cpuacct/%s/%s/cpu.cfs_quota_us", CGROUP_BASE, PARENT_CGROUP, child_path);
        if (write_to_file(limit_path, limits->cpu_quota) != 0) {
            fprintf(stderr, "Failed to set cpu quota\n");
            return -1;
        }
    }

    // Add process to the cgroup
    snprintf(tasks_path, sizeof(tasks_path), "%s/cpu,cpuacct/%s/%s/tasks", CGROUP_BASE, PARENT_CGROUP, child_path);
    if (write_to_file(tasks_path, child_path) != 0) {
        fprintf(stderr, "Failed to add process to cpu cgroup\n");
        return -1;
    }

    printf("Cgroups v1 setup complete for PID %d.\n", child_pid);
    return 0;
}

/**
 * cgroup_cleanup - v1 cleanup function
 */
void cgroup_cleanup(pid_t child_pid) {
    char child_path[128];
    snprintf(child_path, sizeof(child_path), "%d", child_pid);
    char full_path[256];

    // Remove child memory dir
    snprintf(full_path, sizeof(full_path), "%s/memory/%s/%s", CGROUP_BASE, PARENT_CGROUP, child_path);
    rmdir(full_path);
    // Remove child cpu dir
    snprintf(full_path, sizeof(full_path), "%s/cpu,cpuacct/%s/%s", CGROUP_BASE, PARENT_CGROUP, child_path);
    rmdir(full_path);
    
    // Try remove parent dirs (will fail if not empty)
    snprintf(full_path, sizeof(full_path), "%s/memory/%s", CGROUP_BASE, PARENT_CGROUP);
    rmdir(full_path);
    snprintf(full_path, sizeof(full_path), "%s/cpu,cpuacct/%s", CGROUP_BASE, PARENT_CGROUP);
    rmdir(full_path);

    printf("Cgroups v1 cleaned up for PID %d.\n", child_pid);
}