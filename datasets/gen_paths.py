#
# Project: HAT-trie NG
# Version: 1.0
# File:    gen_paths.py
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

import os
import random
import string

def generate_inode_mapping_file(output_filename, total_entries):
    target_path_length = 4096
    max_filename_length = 255

    # A pool of realistic UNIX/ZFS-style dataset and directory components
    pool_components = [
        "tank", "jail", "usr", "local", "shared", "data", "zpool", "backup",
        "archive", "vmail", "www", "mysql", "postgres", "homes", "projects",
        "releases", "staging", "cluster", "nodes", "logs", "metrics", "secure"
    ]
    
    print(f"Generating {total_entries:,} entries with deep paths and long filenames into {output_filename}...")

    # Use a large buffer (8MB) to keep file writing performance optimal
    with open(output_filename, "w", buffering=8388608) as file_handle:
        for i in range(1, total_entries + 1):
            # Generate a realistic 64-bit ZFS object ID / inode number
            #inode = random.randint(1000000000, 99999999999)
            
            # Alternate path styles for distribution variety
            if i % 3 == 0:
                # Type 1: Deep path hitting close to 4096 bytes, WITH a long filename
                base_prefix = f"/tank/{random.choice(pool_components)}/dataset_{i % 500}/"
                
                # Generate a long filename (up to ~240 chars to stay safely under the 255 FS limit)
                name_tokens = [random.choice(pool_components), "snapshot", "archive", "export", str(i), "final", "verified"]
                random.shuffle(name_tokens)
                long_name_core = "_".join(name_tokens)
                # Pad it out so it's quite long (e.g., ~180-220 characters)
                filename = f"file_{long_name_core}_" + ("x" * random.randint(100, 180)) + ".tar.zst"
                
                # Trim filename if it somehow exceeds 255 characters
                if len(filename) > max_filename_length:
                    filename = filename[:max_filename_length - 8] + ".tar.zst"

                # Build a non-repetitive deep path to fill out the remaining length up to 4096
                path_segments = []
                current_len = len(base_prefix) + len(filename)
                
                while current_len < target_path_length - 30:
                    seg = f"{random.choice(pool_components)}_{random.randint(10, 9999)}/"
                    path_segments.append(seg)
                    current_len += len(seg)
                    
                path = base_prefix + "".join(path_segments) + filename
                
            elif i % 3 == 1:
                # Type 2: Medium length path with a moderately long filename
                filename = f"document_export_{i}_" + ("sub_" * 10) + "final.pdf"
                path = f"/zpool0/homedir/user_{i % 10000}/projects/app_{i % 50}/docs/{filename}"
            else:
                # Type 3: Shorter system or log path with standard filename
                path = f"/var/log/zfs_audit/{random.choice(pool_components)}_%Y%m%d_{i}.log"
                
            # Write inode and path separated by a space
            file_handle.write(f"{path}\n")
            
            # Print progress every 1 million entries
            if i % 1000000 == 0:
                print(f"Progress: {i:,} entries written...")

    print("Generation complete!")

if __name__ == "__main__":
    generate_inode_mapping_file("20M_paths.dat", 20000000)
