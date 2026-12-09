%
% Project: HAT-trie NG
% Version: 1.0
% File:    hat_trie_example.m
%
% Copyright (C) 2026 Dr. Nikolas Askitis
%
% This file is part of HAT-trie NG.
%
% Licensed under the GNU General Public License
% version 3.0 only (GPL-3.0-only). See LICENSE for details.
% SPDX-License-Identifier: GPL-3.0-only
%

% HAT-trie NG hello world (MATLAB / GNU Octave).
%
% Copy into your own project: bindings/matlab/  (HAT_trie.m, build.m, src/ and the compiled hat_trie_mex).
% Build the MEX file once (`make bindings` does it with Octave; in MATLAB run `build` inside that folder).
% Run:  matlab -batch hat_trie_example        or        octave --no-gui hat_trie_example.m
addpath(fullfile(fileparts(mfilename('fullpath')), '..', '..', 'bindings', 'matlab'));

ds = HAT_trie(2048, 16384);   % HAT_trie_init(hash_slots, bucket_size_lim); HAT_trie() uses the defaults

disp(ds.insert('apple', 1))                 % 1 (true): new key, payload 1
disp(ds.insert('apple', 9))                 % 0 (false): already there, payload unchanged
[p, found] = ds.search('apple'); disp([p found])    % 1 1
[p, found] = ds.search('pear');  disp([p found])    % 0 0: not found
disp(ds.update('apple', 2))                 % 1
[p, ~] = ds.search('apple'); disp(p)        % 2
disp(ds.remove('apple'))                    % 1
ds.insert({'a', 'b', 'c'}, uint64([1 2 3]));   % every operation is vectorised: a cell array of keys in one call
fprintf('destroy (max depth) -> %d\n', ds.destroy());   % frees the trie (clearing ds does this too)
