// process.h

#ifndef PROCESS_H
#define PROCESS_H

#include <sys/types.h>
#include <stdbool.h> // For bool type

// A struct to pass configuration to the child process
typedef struct {
    char** argv;   // The command to run (e.g., ["/bin/sh", NULL])
    int read_fd; // The read-end of the sync pipe
    bool use_overlay; // Flag for Step 3
    
    // --- THIS IS THE FIX (Phase 3.2) ---
    char* volume_host_path;
    char* volume_guest_path;
    // --- END FIX ---

} ChildConfig;

// This will be the entry point for the child process.
int child_function(void* arg);

// This will be called by main() to spawn the new process.
pid_t spawn_child(ChildConfig* config);

#endif // PROCESS_H