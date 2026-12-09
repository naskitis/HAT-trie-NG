%
% Project: HAT-trie NG
% Version: 1.0
% File:    HAT_trie.m
%
% Copyright (C) 2026 Dr. Nikolas Askitis
%
% This file is part of HAT-trie NG.
%
% Licensed under the GNU General Public License
% version 3.0 only (GPL-3.0-only). See LICENSE for details.
% SPDX-License-Identifier: GPL-3.0-only
%

classdef HAT_trie < handle
    % HAT_trie  HAT-trie NG dictionary: string keys to 8-byte payload words. Names follow the C API.
    %
    %   ds = HAT_trie(2048, 16384);               % HAT_trie_init(hash_slots, bucket_size_lim); HAT_trie() = defaults
    %   ds.insert('apple', 1);                    % logical: true if the key was new
    %   [p, found] = ds.search('apple');          % p = uint64(1), found = true
    %   ds.insert({'a','b','c'}, uint64([1 2 3])) % every operation is vectorised: pass a cell array of keys
    %   ds.destroy();                             % returns the max trie depth (also done when ds is cleared)
    %
    % Keys: char vectors (UTF-8), uint8 vectors (binary keys) or cell arrays of them. Payloads: uint64 (the full
    % 64-bit word), double (whole numbers up to 2^53) or a char vector of at most 8 bytes; a scalar payload is
    % applied to every key. Build the MEX file once with build.m.
    properties (Access = private)
        h = uint64(0)
    end
    methods
        function obj = HAT_trie(hash_slots, bucket_size_lim)
            if nargin < 1, hash_slots = 0; end
            if nargin < 2, bucket_size_lim = 0; end
            obj.h = hat_trie_mex('init', hash_slots, bucket_size_lim);
        end
        function tf = insert(obj, keys, payload)
            if nargin < 3, payload = uint64(0); end
            tf = hat_trie_mex('insert', obj.h, keys, payload);
        end
        function tf = update(obj, keys, payload)
            tf = hat_trie_mex('update', obj.h, keys, payload);
        end
        function tf = remove(obj, keys)
            tf = hat_trie_mex('remove', obj.h, keys);
        end
        function [payload, found] = search(obj, keys)
            [payload, found] = hat_trie_mex('search', obj.h, keys);
        end
        function s = get_stats(obj)
            s = hat_trie_mex('stats', obj.h);
        end
        function v = version(obj)
            v = hat_trie_mex('version', obj.h);
        end
        function depth = destroy(obj)
            depth = hat_trie_mex('destroy', obj.h);   % NaN if already destroyed
            obj.h = uint64(0);
        end
        function delete(obj)
            if obj.h ~= 0, hat_trie_mex('destroy', obj.h); obj.h = uint64(0); end
        end
    end
end
