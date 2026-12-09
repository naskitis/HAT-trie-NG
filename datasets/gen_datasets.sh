#! /bin/bash

#
# Project: HAT-trie NG
# Version: 1.0
# File:    gen_datasets.sh
#
# Copyright (C) 2026 Dr. Nikolas Askitis
#
# This file is part of HAT-trie NG.
#
# Licensed under the GNU General Public License
# version 3.0 only (GPL-3.0-only). See LICENSE for details.
# SPDX-License-Identifier: GPL-3.0-only
#

python3 gen_ids.py -o 180m_sha.dat 180000000 sha
python3 gen_ids.py -o 600m_mongo.dat 600000000 mongo
python3 gen_ids.py -o 7m_4096sha.dat 7000000 sha4096
python3 gen_paths.py
python3 gen_inodes.py
