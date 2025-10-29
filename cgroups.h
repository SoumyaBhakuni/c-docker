// cgroups.h

#ifndef CGROUPS_H
#define CGROUPS_H

#include <sys/types.h>

// Struct for Cgroup v1
typedef struct {
    char* memory_limit; // e.g., "52428800"
    char* cpu_quota;    // e.g., "10000"
} CgroupLimits;

// Sets up the cgroups for the container
int cgroup_setup(pid_t child_pid, CgroupLimits* limits);

// Cleans up the cgroups after the container exits
void cgroup_cleanup(pid_t child_pid);

#endif // CGROUPS_H