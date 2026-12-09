#
# Project: HAT-trie NG
# Version: 1.0
# File:    gen_inodes.py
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
    print(f"Generating {total_entries:,} entries with deep paths and long filenames into {output_filename}...")

    # Use a large buffer (8MB) to keep file writing performance optimal
    with open(output_filename, "w", buffering=8388608) as file_handle:
        for i in range(1, total_entries + 1):
            # Generate a realistic 64-bit ZFS object ID / inode number
            inode = random.randint(1000000000, 99999999999)

            file_handle.write(f"{inode}\n")
            # Print progress every 1 million entries
            if i % 1000000 == 0:
                print(f"Progress: {i:,} entries written...")

    print("Generation complete!")

if __name__ == "__main__":
    generate_inode_mapping_file("inodes_only.dat", 500000000)
