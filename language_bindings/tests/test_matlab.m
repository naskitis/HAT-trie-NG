%
% Project: HAT-trie NG
% Version: 1.0
% File:    test_matlab.m
%
% Copyright (C) 2026 Dr. Nikolas Askitis
%
% This file is part of HAT-trie NG.
%
% Licensed under the GNU General Public License
% version 3.0 only (GPL-3.0-only). See LICENSE for details.
% SPDX-License-Identifier: GPL-3.0-only
%

% Runs tests/vectors.tsv and the random workload against the MEX binding. Works in MATLAB and GNU Octave:
%   matlab -batch "run('tests/test_matlab.m')"     or     octave --no-gui tests/test_matlab.m
1;
function k = unhex(h)
  if isempty(h), k = zeros(1, 0, 'uint8'); else, k = uint8(sscanf(h, '%2x')).'; end
end
function v = u64(s)                       % exact decimal -> uint64 (uint64 arithmetic, no round trip through double)
  v = uint64(0); for c = s, v = v * uint64(10) + uint64(c - '0'); end
end
function check(ok, what), if ~ok, error('FAIL %s', what); end, end
function each(path, kind, fn)            % fn(index_start, keys, p1, p2) per batch of one record kind
  chunk = 4000; fid = fopen(path); i = 0;
  while true
    lines = {}; while numel(lines) < chunk, l = fgetl(fid); if ~ischar(l), break; end, lines{end + 1} = l; end
    if isempty(lines), break; end
    keys = {}; p1 = []; p2 = [];
    for j = 1:numel(lines)
      f = strsplit(lines{j}, char(9), 'CollapseDelimiters', false);
      if f{1} ~= kind, continue; end
      keys{end + 1} = unhex(f{2}); p1(end + 1) = str2double(f{3}(max(1, end - 14):end)); p2(end + 1) = str2double(f{4}(max(1, end - 14):end));
    end
    if ~isempty(keys), fn(i, keys, uint64(p1), uint64(p2)); i = i + numel(keys); end
  end
  fclose(fid);
end
function f = getfound(d, k), [~, f] = d.search(k); end
function f = fields(line), f = strsplit(line, char(9), 'CollapseDelimiters', false); end

here = fileparts(mfilename('fullpath'));
addpath(fullfile(here, '..', 'bindings', 'matlab'));
ds = HAT_trie(2048, 16384);

fid = fopen(fullfile(here, 'vectors.tsv')); n = 0;
while true
  line = fgetl(fid); if ~ischar(line), break; end
  if isempty(line) || line(1) == '#', continue; end
  f = fields(line); key = unhex(f{2}); expect = f{4}; n = n + 1;
  try
    switch f{1}
      case 'insert', got = char('0' + ds.insert(key, u64(f{3})));
      case 'update', got = char('0' + ds.update(key, u64(f{3})));
      case 'remove', got = char('0' + ds.remove(key));
      otherwise
        [p, found] = ds.search(key);
        if ~found, got = '0'; elseif isequal(p, u64(expect(3:end))), got = expect; else, got = 'mismatch'; end
    end
  catch
    got = 'err';
  end
  check(strcmp(got, expect), sprintf('%s %s: got %s want %s', f{1}, f{2}(1:min(16, end)), got, expect));
end
fclose(fid);

% vectorised API, char keys, UTF-8, strings and uint64 payloads
check(isequal(ds.insert({'apple', 'pear', char([104 195 169 108 108 111])}, uint64([1 2 3])), [true true true]), 'vector insert');
[p, found] = ds.search({'apple', 'plum', char([104 195 169 108 108 111])});
check(isequal(p, uint64([1 0 3])) && isequal(found, [true false true]), 'vector search');
ds.insert('str', '12345678'); [p, ~] = ds.search('str'); check(strcmp(char(typecast(p, 'uint8')), '12345678'), '8-byte string');
ds.insert('max', intmax('uint64')); [p, ~] = ds.search('max'); check(p == intmax('uint64'), 'max payload');
st = ds.get_stats(); check(st.hash_slots == 2048 && ~isempty(st.allocator) && ~isempty(ds.version()), 'stats');
try, HAT_trie(1, 16384); check(false, 'bad init'); catch, end
try, HAT_trie(2048, 1); check(false, 'bad init'); catch, end
d2 = HAT_trie(1024, 16384); d2.destroy();
check(ds.destroy() > 0 && isnan(ds.destroy()), 'destroy');
try, ds.search('x'); check(false, 'use after destroy'); catch, end

% ---- random workload: stream tests/data/random.tsv in chunks, vectorised calls
rpath = getenv('HAT_TRIE_RANDOM'); if isempty(rpath), rpath = fullfile(here, 'data', 'random.tsv'); end
if exist(rpath, 'file')
  for cfg = [512 16; 2048 16384].'
    d = HAT_trie(cfg(1), cfg(2)); np = 0;
    each(rpath, 'P', @(i, k, p1, p2) check(all(d.insert(k, p1)), 'insert'));
    each(rpath, 'P', @(i, k, p1, p2) check(isequal(d.search(k), p1) && ~any(d.insert(k, p1 + 1)) && isequal(d.search(k), p1), 'search / no overwrite'));
    each(rpath, 'P', @(i, k, p1, p2) check(all(d.update(k, p2)) && isequal(d.search(k), p2), 'update'));
    each(rpath, 'A', @(i, k, p1, p2) check(~any(d.update(k, 1)) && ~any(d.remove(k)) && ~any(getfound(d, k)), 'absent'));
    each(rpath, 'P', @(i, k, p1, p2) check(all(d.remove(k(mod(i + (0:numel(k) - 1), 2) == 0))), 'remove even'));
    each(rpath, 'P', @(i, k, p1, p2) check(isequal(getfound(d, k), mod(i + (0:numel(k) - 1), 2) == 1), 'found after remove'));
    each(rpath, 'P', @(i, k, p1, p2) check(isequal(d.remove(k), mod(i + (0:numel(k) - 1), 2) == 1), 'second remove'));
    each(rpath, 'P', @(i, k, p1, p2) check(~any(getfound(d, k)), 'found after all removed'));
    check(d.get_stats().hash_slots == cfg(1), 'stats'); d.destroy();
  end
  printf('matlab: random workload OK (10000 keys x 2 configs)\n');
else
  printf('matlab: random workload skipped (run tests/gen_random.py)\n');
end
printf('matlab: %d vectors OK\n', n);
