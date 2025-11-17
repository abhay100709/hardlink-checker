# Hard Link Consistency Checker

A C program that scans directories to identify all hard-linked files and checks for metadata inconsistencies between hard links.

## Overview

Hard links are multiple directory entries that point to the same inode (the same file data on disk). Since hard links refer to the same physical file, they should have identical metadata (size, modification time, permissions, ownership, etc.). This tool:

1. Recursively scans a directory tree
2. Identifies all sets of hard-linked files (files sharing the same inode)
3. Verifies that all hard links in each group have consistent metadata
4. Reports any inconsistencies found

## Features

- **Recursive directory scanning**: Traverses entire directory trees
- **Hard link detection**: Groups files by their inode number and device ID
- **Comprehensive consistency checks**: Verifies:
  - File size
  - Modification time (mtime)
  - File permissions
  - Ownership (UID/GID)
  - Inode numbers (should match for true hard links)
  - Link counts
- **Detailed reporting**: Shows all hard link groups with full metadata and any inconsistencies found
- **Error handling**: Reports files that cannot be accessed or stat'd

## Requirements

- C compiler with C11 support (GCC or Clang)
- POSIX-compliant system (Linux, macOS, BSD)
- Make utility (optional, for using the Makefile)

## Building

### Using Make (Recommended)

```bash
make
```

This will compile the program and create an executable named `hardlink_checker`.

### Manual Compilation

```bash
gcc -Wall -Wextra -std=c11 -D_GNU_SOURCE -o hardlink_checker hardlink_checker.c
```

### Clean Build Artifacts

```bash
make clean
```

## Usage

```bash
./hardlink_checker [directory]
```

- **Without arguments**: Scans the current directory (`.`)
- **With directory argument**: Scans the specified directory

### Examples

```bash
# Scan current directory
./hardlink_checker

# Scan a specific directory
./hardlink_checker /home/user/documents

# Scan root directory (may require sudo)
sudo ./hardlink_checker /
```

## Output

The program provides:

1. **Progress information**: Shows which directory is being scanned
2. **Hard link groups**: For each set of hard-linked files:
   - Inode number and device ID
   - All paths that are hard links to the same file
   - Complete metadata for each hard link
3. **Consistency status**: Reports whether all hard links have consistent metadata
4. **Summary**: Total number of hard link groups and how many have inconsistencies

### Example Output

```
Hard Link Consistency Checker
=============================
Scanning directory: /tmp

Found 2 hard link group(s)

=== Hard Link Group (Inode: 12345678, Device: 64769) ===
Number of hard links: 2
  [1] /tmp/file1.txt
      Size: 1024 bytes
      Modified: Wed Dec 13 10:30:00 2023
      Permissions: 644
      Owner: UID=1000, GID=1000
      Link count: 2
  [2] /tmp/file2.txt
      Size: 1024 bytes
      Modified: Wed Dec 13 10:30:00 2023
      Permissions: 644
      Owner: UID=1000, GID=1000
      Link count: 2

✓ All hard links are consistent
```

If inconsistencies are found, the output will include a detailed explanation:

```
*** INCONSISTENCY DETECTED ***
Reason: Size mismatch: '/path/to/file2' (2048) vs '/path/to/file1' (1024);
```

## How It Works

### Algorithm

1. **Directory Traversal**: Uses `nftw()` (file tree walk) to recursively scan the directory tree
2. **Hard Link Detection**: Identifies files with `st_nlink > 1` (multiple hard links)
3. **Grouping**: Groups files by their `(inode, device)` pair
4. **Verification**: For each group:
   - Re-stats all files to get current metadata
   - Compares metadata across all hard links
   - Reports any mismatches

### Data Structures

- **`file_entry_t`**: Stores a file path and its stat information
- **`hardlink_group_t`**: Represents a group of hard-linked files sharing the same inode

### Key Functions

- `process_file()`: Callback for `nftw()` that processes each file
- `add_file_to_group()`: Adds a file to the appropriate hard link group
- `check_group_consistency()`: Verifies metadata consistency across hard links
- `print_group()`: Displays information about a hard link group

## Exit Codes

- `0`: Success, no inconsistencies found (or no hard links found)
- `1`: Inconsistencies detected or error occurred

## Limitations

- Maximum of 100 hard links per inode (configurable via `MAX_LINKS_PER_INODE`)
- Maximum path length of 4096 characters (configurable via `MAX_PATH_LEN`)
- Does not follow symbolic links (by design, using `FTW_PHYS`)
- Requires read access to all directories and files being scanned

## Creating Test Hard Links

To test the program, you can create hard links:

```bash
# Create a file
echo "Hello, World!" > original.txt

# Create a hard link
ln original.txt link1.txt

# Create another hard link
ln original.txt link2.txt

# Now scan the directory
./hardlink_checker .
```

## Troubleshooting

### Permission Denied

If you encounter "Permission denied" errors, you may need to run with appropriate permissions:

```bash
sudo ./hardlink_checker /protected/directory
```

### Memory Issues

If scanning very large directory trees with many hard links, you may need to increase `max_groups` in the code.

## Code Structure

```
hardlink_checker.c
├── Data Structures
│   ├── file_entry_t          - File path and stat info
│   └── hardlink_group_t      - Group of hard-linked files
├── Global Variables
│   ├── hardlink_groups       - Array of all hard link groups
│   └── num_groups            - Number of groups found
├── Main Functions
│   ├── main()                - Entry point and orchestration
│   ├── process_file()        - File tree walk callback
│   ├── add_file_to_group()   - Grouping logic
│   ├── check_group_consistency() - Verification logic
│   └── print_group()         - Output formatting
└── Utility Functions
    └── (uses standard library functions)
```

## License

This project is provided as-is for educational and practical use.

## Contributing

Feel free to submit issues or pull requests if you find bugs or have suggestions for improvements.

## Author

Created as a tool for analyzing file system hard link consistency.

