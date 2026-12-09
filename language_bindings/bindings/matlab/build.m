%
% Project: HAT-trie NG
% Version: 1.0
% File:    build.m
%
% Copyright (C) 2026 Dr. Nikolas Askitis
%
% This file is part of HAT-trie NG.
%
% Licensed under the GNU General Public License
% version 3.0 only (GPL-3.0-only). See LICENSE for details.
% SPDX-License-Identifier: GPL-3.0-only
%

function build()
% BUILD  Compiles hat_trie_mex (run once, from MATLAB or GNU Octave). Needs a C compiler set up for mex/mkoctfile.
here = fileparts(mfilename('fullpath'));
src  = fullfile(here, 'src');
files = {fullfile(src, 'hat_trie_mex.c'), fullfile(src, 'hat_trie_capi.c'), fullfile(src, 'hat_trie_ts.c'), fullfile(src, 'nikolas_askitis_hat_trie_ng.c')};
if exist('OCTAVE_VERSION', 'builtin')
    mkoctfile('--mex', ['-I' src], '-o', fullfile(here, 'hat_trie_mex'), files{:});
else
    mex('-R2018a', ['-I' src], '-output', fullfile(here, 'hat_trie_mex'), files{:});
end
end
