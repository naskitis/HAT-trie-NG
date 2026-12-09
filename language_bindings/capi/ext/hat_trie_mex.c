/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_mex.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * This file is part of HAT-trie NG.
 *
 * Licensed under the GNU General Public License
 * version 3.0 only (GPL-3.0-only). See LICENSE for details.
 * SPDX-License-Identifier: GPL-3.0-only
 */

/*
 * MATLAB / GNU Octave MEX file: one gateway function, hat_trie_mex(command, ...). Everything is vectorised
 * (a char vector, a uint8 vector, or a cell array of them as keys), so the MEX call overhead is paid once per
 * batch. The C sources are compiled in. HAT_trie.m wraps this in a handle class.
 *
 *   h = hat_trie_mex('init', hash_slots, bucket_size_lim)       tf = hat_trie_mex('insert', h, keys, payload)
 *   tf = hat_trie_mex('update', h, keys, payload)               tf = hat_trie_mex('remove', h, keys)
 *   [payload, found] = hat_trie_mex('search', h, keys)          s = hat_trie_mex('stats', h)
 *   v = hat_trie_mex('version', h)                              depth = hat_trie_mex('destroy', h)
 * Payloads are uint64 (any numeric class holding whole numbers is accepted) or char (<= 8 bytes).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mex.h"
#include "hat_trie_capi.h"

#define MAXLIVE 4096
static hat_trie *live[MAXLIVE];
static int nlive;

static void cleanup(void)
{
    while (nlive > 0) hat_free(live[--nlive]);
}

static int is_live(hat_trie *t) { int i; for (i = 0; i < nlive; i++) if (live[i] == t) return 1; return 0; }

static hat_trie *get_handle(const mxArray *a)
{
    hat_trie *t;
    if (!mxIsUint64(a) || mxGetNumberOfElements(a) != 1) mexErrMsgIdAndTxt("HAT_trie:handle", "invalid HAT_trie handle");
    t = (hat_trie *)(uintptr_t)(*(uint64_t *)mxGetData(a));
    if (!t || !is_live(t)) mexErrMsgIdAndTxt("HAT_trie:destroyed", "HAT_trie is destroyed");
    return t;
}

static void rc_error(int rc)
{
    if (rc == HAT_ENOMEM) mexErrMsgIdAndTxt("HAT_trie:memory", "HAT_trie: out of memory");
    if (rc == HAT_ETOOLONG) mexErrMsgIdAndTxt("HAT_trie:keyTooLong", "HAT_trie: key longer than %u bytes", HAT_MAX_KEY_LEN);
    mexErrMsgIdAndTxt("HAT_trie:invalid", "HAT_trie: invalid argument");
}

/* keys: a char row vector, a uint8 vector, or a cell array of those */
static mwSize key_count(const mxArray *k) { return mxIsCell(k) ? mxGetNumberOfElements(k) : 1; }

/* Key i as (pointer, length): a uint8 vector is used in place; a char vector is converted to UTF-8 (mxMalloc'd,
 * freed by MATLAB when the call returns). */
static const uint8_t *key_at(const mxArray *keys, mwSize i, size_t *len)
{
    const mxArray *k = mxIsCell(keys) ? mxGetCell(keys, i) : keys;
    if (!k) mexErrMsgIdAndTxt("HAT_trie:key", "empty cell in keys");
    if (mxIsChar(k)) {
#ifdef MATLAB_MEX_FILE
        char *s = mxArrayToUTF8String(k);
#else
        char *s = mxArrayToString(k);
#endif
        if (!s) mexErrMsgIdAndTxt("HAT_trie:key", "cannot convert key to a string");
        *len = strlen(s);
        return (const uint8_t *)s;
    }
    if (mxIsUint8(k) || mxIsInt8(k)) {
        *len = mxGetNumberOfElements(k);
        return (const uint8_t *)mxGetData(k);
    }
    mexErrMsgIdAndTxt("HAT_trie:key", "keys must be char vectors, uint8 vectors, or a cell array of them");
    return NULL;
}

static uint64_t payload_at(const mxArray *pl, mwSize i)
{
    mwSize n = mxGetNumberOfElements(pl);
    uint64_t w = 0;
    if (n == 0) return 0;
    if (mxIsChar(pl)) {                                /* an 8-byte string: the whole char vector is one payload */
        char *s = mxArrayToString(pl); size_t l = strlen(s);
        if (l > 8) mexErrMsgIdAndTxt("HAT_trie:payload", "an 8-byte string payload may be at most 8 bytes");
        memcpy(&w, s, l); return w;
    }
    i %= n;                                            /* recycle */
    if (mxIsUint64(pl)) return ((const uint64_t *)mxGetData(pl))[i];
    if (mxIsDouble(pl)) {
        double d = mxGetPr(pl)[i];
        if (!(d >= 0) || d != (double)(uint64_t)d || d > 9007199254740992.0)
            mexErrMsgIdAndTxt("HAT_trie:payload", "double payloads must be whole numbers in [0, 2^53]; use uint64 for the full 64-bit word");
        return (uint64_t)d;
    }
    if (mxIsNumeric(pl)) {                             /* other integer classes: convert via double (exact for <= 2^53) */
        mxArray *args[1] = {(mxArray *)pl}, *out = NULL; double d;
        if (mexCallMATLAB(1, &out, 1, args, "double") != 0) mexErrMsgIdAndTxt("HAT_trie:payload", "unsupported payload class");
        d = mxGetPr(out)[i];
        mxDestroyArray(out);
        if (!(d >= 0) || d != (double)(uint64_t)d) mexErrMsgIdAndTxt("HAT_trie:payload", "payload must be a non-negative whole number");
        return (uint64_t)d;
    }
    mexErrMsgIdAndTxt("HAT_trie:payload", "payload must be uint64, a numeric array, or char (<= 8 bytes)");
    return 0;
}

static const char *STAT_NAMES[] = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
    "num_tries", "max_trie_depth", "allocator", "SIMD_details"};

void mexFunction(int nlhs, mxArray *plhs[], int nrhs, const mxArray *prhs[])
{
    char cmd[16];
    mwSize n, i;
    (void)nlhs;
    if (nrhs < 1 || !mxIsChar(prhs[0]) || mxGetString(prhs[0], cmd, sizeof cmd)) mexErrMsgIdAndTxt("HAT_trie:usage", "hat_trie_mex(command, ...)");
    mexAtExit(cleanup);

    if (!strcmp(cmd, "init")) {
        hat_trie *t = hat_new(nrhs > 1 ? (uint32_t)mxGetScalar(prhs[1]) : 0, nrhs > 2 ? (uint32_t)mxGetScalar(prhs[2]) : 0);
        if (!t) mexErrMsgIdAndTxt("HAT_trie:init", "HAT_trie_init failed: hash_slots / bucket_size_lim out of range");
        if (nlive >= MAXLIVE) { hat_free(t); mexErrMsgIdAndTxt("HAT_trie:init", "too many live HAT_trie objects"); }
        live[nlive++] = t;
        plhs[0] = mxCreateNumericMatrix(1, 1, mxUINT64_CLASS, mxREAL);
        *(uint64_t *)mxGetData(plhs[0]) = (uint64_t)(uintptr_t)t;
        return;
    }
    if (nrhs < 2) mexErrMsgIdAndTxt("HAT_trie:usage", "missing handle");

    if (!strcmp(cmd, "destroy")) {
        hat_trie *t = NULL; uint64_t depth; int j;
        if (mxIsUint64(prhs[1]) && mxGetNumberOfElements(prhs[1]) == 1) t = (hat_trie *)(uintptr_t)(*(uint64_t *)mxGetData(prhs[1]));
        plhs[0] = mxCreateDoubleScalar(mxGetNaN());                          /* NaN: unknown or already destroyed */
        if (!t || !is_live(t)) return;
        for (j = 0; j < nlive; j++) if (live[j] == t) { live[j] = live[--nlive]; break; }
        depth = hat_free(t);
        mxGetPr(plhs[0])[0] = (double)depth;
        return;
    }

    hat_trie *t = get_handle(prhs[1]);

    if (!strcmp(cmd, "insert") || !strcmp(cmd, "update")) {
        int update = cmd[0] == 'u';
        mxLogical *out;
        if (nrhs < (update ? 4 : 3)) mexErrMsgIdAndTxt("HAT_trie:usage", update ? "update(h, keys, payload)" : "insert(h, keys[, payload])");
        n = key_count(prhs[2]);
        plhs[0] = mxCreateLogicalMatrix(1, n);
        out = mxGetLogicals(plhs[0]);
        for (i = 0; i < n; i++) {
            size_t len; const uint8_t *k = key_at(prhs[2], i, &len);
            uint64_t p = nrhs > 3 ? payload_at(prhs[3], i) : 0;
            int rc = update ? hat_update(t, k, len, p) : hat_insert(t, k, len, p);
            if (rc < 0) rc_error(rc);
            out[i] = rc == 1;
        }
    } else if (!strcmp(cmd, "remove")) {
        mxLogical *out;
        if (nrhs < 3) mexErrMsgIdAndTxt("HAT_trie:usage", "remove(h, keys)");
        n = key_count(prhs[2]);
        plhs[0] = mxCreateLogicalMatrix(1, n);
        out = mxGetLogicals(plhs[0]);
        for (i = 0; i < n; i++) {
            size_t len; const uint8_t *k = key_at(prhs[2], i, &len);
            int rc = hat_remove(t, k, len);
            if (rc < 0) rc_error(rc);
            out[i] = rc == 1;
        }
    } else if (!strcmp(cmd, "search")) {
        uint64_t *pay; mxLogical *found;
        if (nrhs < 3) mexErrMsgIdAndTxt("HAT_trie:usage", "search(h, keys)");
        n = key_count(prhs[2]);
        plhs[0] = mxCreateNumericMatrix(1, n, mxUINT64_CLASS, mxREAL);
        plhs[1] = mxCreateLogicalMatrix(1, n);
        pay = (uint64_t *)mxGetData(plhs[0]);
        found = mxGetLogicals(plhs[1]);
        for (i = 0; i < n; i++) {
            size_t len; const uint8_t *k = key_at(prhs[2], i, &len); uint64_t v = 0;
            int rc = hat_search(t, k, len, &v);
            if (rc < 0) rc_error(rc);
            pay[i] = rc == 1 ? v : 0;
            found[i] = rc == 1;
        }
    } else if (!strcmp(cmd, "stats")) {
        hat_stats st; const uint64_t *v = (const uint64_t *)&st; mxArray *s;
        int nf = (int)(sizeof STAT_NAMES / sizeof *STAT_NAMES), f;
        if (hat_get_stats(t, &st) < 0) rc_error(HAT_EINVAL);
        s = mxCreateStructMatrix(1, 1, nf, STAT_NAMES);
        for (f = 0; f < nf - 2; f++) mxSetFieldByNumber(s, 0, f, mxCreateDoubleScalar((double)v[f]));
        mxSetFieldByNumber(s, 0, nf - 2, mxCreateString(st.allocator));
        mxSetFieldByNumber(s, 0, nf - 1, mxCreateString(st.SIMD_details));
        plhs[0] = s;
    } else if (!strcmp(cmd, "version")) {
        char buf[4096];
        hat_version(t, buf, sizeof buf);
        plhs[0] = mxCreateString(buf);
    } else {
        mexErrMsgIdAndTxt("HAT_trie:usage", "unknown command '%s'", cmd);
    }
}
