#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <errno.h>
#include <stdbool.h>
#include <time.h>
#include <unistd.h>
#include <ftw.h>

#define MAX_PATH_LEN 4096
#define MAX_LINKS_PER_INODE 100

/* Structure to hold file information */
typedef struct {
    char path[MAX_PATH_LEN];
    struct stat stat_info;
} file_entry_t;

/* Structure to hold hard link group (files sharing same inode) */
typedef struct {
    ino_t inode;
    dev_t device;
    int count;
    file_entry_t files[MAX_LINKS_PER_INODE];
    bool has_inconsistency;
    char inconsistency_reason[512];
} hardlink_group_t;

/* Global structures to collect all file information */
hardlink_group_t *hardlink_groups = NULL;
int num_groups = 0;
int max_groups = 1000;

/* Function to add or update a hard link group */
void add_file_to_group(const char *path, const struct stat *st) {
    int i;
    
    /* Find existing group with same inode and device */
    for (i = 0; i < num_groups; i++) {
        if (hardlink_groups[i].inode == st->st_ino && 
            hardlink_groups[i].device == st->st_dev) {
            
            /* Add file to this group if not full */
            if (hardlink_groups[i].count < MAX_LINKS_PER_INODE) {
                strncpy(hardlink_groups[i].files[hardlink_groups[i].count].path, 
                       path, MAX_PATH_LEN - 1);
                hardlink_groups[i].files[hardlink_groups[i].count].stat_info = *st;
                hardlink_groups[i].count++;
            }
            return;
        }
    }
    
    /* Create new group if not found */
    if (num_groups >= max_groups) {
        max_groups *= 2;
        hardlink_groups = realloc(hardlink_groups, 
                                  max_groups * sizeof(hardlink_group_t));
        if (!hardlink_groups) {
            fprintf(stderr, "Error: Memory allocation failed\n");
            exit(1);
        }
    }
    
    hardlink_groups[num_groups].inode = st->st_ino;
    hardlink_groups[num_groups].device = st->st_dev;
    hardlink_groups[num_groups].count = 1;
    strncpy(hardlink_groups[num_groups].files[0].path, path, MAX_PATH_LEN - 1);
    hardlink_groups[num_groups].files[0].stat_info = *st;
    hardlink_groups[num_groups].has_inconsistency = false;
    hardlink_groups[num_groups].inconsistency_reason[0] = '\0';
    num_groups++;
}

/* Callback function for ftw (file tree walk) */
int process_file(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf) {
    /* Only process regular files, not directories */
    if (typeflag == FTW_F) {
        /* Only add files with link count > 1 (potential hard links) */
        if (sb->st_nlink > 1) {
            add_file_to_group(fpath, sb);
        }
    }
    return 0;
}

/* Check for inconsistencies in a hard link group */
void check_group_consistency(hardlink_group_t *group) {
    if (group->count < 2) {
        return; /* Not enough files to compare */
    }
    
    int i, j;
    struct stat st;
    bool found_inconsistency = false;
    char reasons[512] = {0};
    int reason_len = 0;
    
    /* Re-stat all files to get current state */
    for (i = 0; i < group->count; i++) {
        if (stat(group->files[i].path, &st) != 0) {
            if (reason_len < sizeof(reasons) - 50) {
                reason_len += snprintf(reasons + reason_len, 
                                      sizeof(reasons) - reason_len,
                                      "File '%s' cannot be accessed: %s; ",
                                      group->files[i].path, strerror(errno));
            }
            found_inconsistency = true;
            continue;
        }
        
        /* Compare with first file in group */
        struct stat *first = &group->files[0].stat_info;
        
        /* Check file size */
        if (st.st_size != first->st_size) {
            if (reason_len < sizeof(reasons) - 100) {
                reason_len += snprintf(reasons + reason_len,
                                      sizeof(reasons) - reason_len,
                                      "Size mismatch: '%s' (%ld) vs '%s' (%ld); ",
                                      group->files[i].path, (long)st.st_size,
                                      group->files[0].path, (long)first->st_size);
            }
            found_inconsistency = true;
        }
        
        /* Check modification time */
        if (st.st_mtime != first->st_mtime) {
            if (reason_len < sizeof(reasons) - 100) {
                reason_len += snprintf(reasons + reason_len,
                                      sizeof(reasons) - reason_len,
                                      "mtime mismatch: '%s' (%ld) vs '%s' (%ld); ",
                                      group->files[i].path, (long)st.st_mtime,
                                      group->files[0].path, (long)first->st_mtime);
            }
            found_inconsistency = true;
        }
        
        /* Check permissions */
        if ((st.st_mode & 0777) != (first->st_mode & 0777)) {
            if (reason_len < sizeof(reasons) - 100) {
                reason_len += snprintf(reasons + reason_len,
                                      sizeof(reasons) - reason_len,
                                      "Permission mismatch: '%s' (%o) vs '%s' (%o); ",
                                      group->files[i].path, (unsigned)(st.st_mode & 0777),
                                      group->files[0].path, (unsigned)(first->st_mode & 0777));
            }
            found_inconsistency = true;
        }
        
        /* Check ownership */
        if (st.st_uid != first->st_uid || st.st_gid != first->st_gid) {
            if (reason_len < sizeof(reasons) - 100) {
                reason_len += snprintf(reasons + reason_len,
                                      sizeof(reasons) - reason_len,
                                      "Ownership mismatch: '%s' (uid:%d, gid:%d) vs '%s' (uid:%d, gid:%d); ",
                                      group->files[i].path, st.st_uid, st.st_gid,
                                      group->files[0].path, first->st_uid, first->st_gid);
            }
            found_inconsistency = true;
        }
        
        /* Check inode number (should always match for hard links) */
        if (st.st_ino != first->st_ino) {
            if (reason_len < sizeof(reasons) - 100) {
                reason_len += snprintf(reasons + reason_len,
                                      sizeof(reasons) - reason_len,
                                      "INODE MISMATCH: '%s' (%lu) vs '%s' (%lu) - NOT ACTUAL HARD LINKS!; ",
                                      group->files[i].path, (unsigned long)st.st_ino,
                                      group->files[0].path, (unsigned long)first->st_ino);
            }
            found_inconsistency = true;
        }
        
        /* Check link count */
        if (st.st_nlink != first->st_nlink) {
            if (reason_len < sizeof(reasons) - 100) {
                reason_len += snprintf(reasons + reason_len,
                                      sizeof(reasons) - reason_len,
                                      "Link count mismatch: '%s' (%lu) vs '%s' (%lu); ",
                                      group->files[i].path, (unsigned long)st.st_nlink,
                                      group->files[0].path, (unsigned long)first->st_nlink);
            }
            found_inconsistency = true;
        }
        
        /* Update stored stat info */
        group->files[i].stat_info = st;
    }
    
    group->has_inconsistency = found_inconsistency;
    if (found_inconsistency) {
        strncpy(group->inconsistency_reason, reasons, 
               sizeof(group->inconsistency_reason) - 1);
        group->inconsistency_reason[sizeof(group->inconsistency_reason) - 1] = '\0';
    }
}

/* Print hard link group information */
void print_group(hardlink_group_t *group) {
    printf("\n=== Hard Link Group (Inode: %lu, Device: %lu) ===\n",
           (unsigned long)group->inode, (unsigned long)group->device);
    printf("Number of hard links: %d\n", group->count);
    
    int i;
    for (i = 0; i < group->count; i++) {
        struct stat *st = &group->files[i].stat_info;
        printf("  [%d] %s\n", i + 1, group->files[i].path);
        printf("      Size: %ld bytes\n", (long)st->st_size);
        printf("      Modified: %s", ctime(&st->st_mtime));
        printf("      Permissions: %o\n", (unsigned)(st->st_mode & 0777));
        printf("      Owner: UID=%d, GID=%d\n", st->st_uid, st->st_gid);
        printf("      Link count: %lu\n", (unsigned long)st->st_nlink);
    }
    
    if (group->has_inconsistency) {
        printf("\n*** INCONSISTENCY DETECTED ***\n");
        printf("Reason: %s\n", group->inconsistency_reason);
    } else {
        printf("\n✓ All hard links are consistent\n");
    }
}

int main(int argc, char *argv[]) {
    const char *directory = ".";
    
    if (argc > 1) {
        directory = argv[1];
    }
    
    printf("Hard Link Consistency Checker\n");
    printf("=============================\n");
    printf("Scanning directory: %s\n\n", directory);
    
    /* Allocate initial memory for hard link groups */
    max_groups = 1000;
    hardlink_groups = malloc(max_groups * sizeof(hardlink_group_t));
    if (!hardlink_groups) {
        fprintf(stderr, "Error: Memory allocation failed\n");
        return 1;
    }
    
    /* Walk through directory tree */
    int flags = FTW_PHYS; /* Don't follow symbolic links */
    if (nftw(directory, process_file, 20, flags) != 0) {
        perror("Error walking directory tree");
        free(hardlink_groups);
        return 1;
    }
    
    printf("Found %d hard link group(s)\n\n", num_groups);
    
    if (num_groups == 0) {
        printf("No hard-linked files found in the specified directory.\n");
        free(hardlink_groups);
        return 0;
    }
    
    /* Check consistency for each group */
    int i;
    int inconsistent_count = 0;
    for (i = 0; i < num_groups; i++) {
        check_group_consistency(&hardlink_groups[i]);
        print_group(&hardlink_groups[i]);
        if (hardlink_groups[i].has_inconsistency) {
            inconsistent_count++;
        }
    }
    
    /* Summary */
    printf("\n\n=== Summary ===\n");
    printf("Total hard link groups: %d\n", num_groups);
    printf("Groups with inconsistencies: %d\n", inconsistent_count);
    printf("Groups without inconsistencies: %d\n", num_groups - inconsistent_count);
    
    free(hardlink_groups);
    return (inconsistent_count > 0) ? 1 : 0;
}

