/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_r.c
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
 * R package native code (.Call interface). Everything is vectorised: one call inserts / searches / updates /
 * removes a whole vector of keys, so R's per-call overhead is paid once per batch rather than once per key.
 * Keys: a character vector (UTF-8) or a list of raw vectors (binary keys); both are used in place. Payloads: numeric (whole numbers up to 2^53), character (<= 8 bytes each),
 * or a list of raw vectors (<= 8 bytes each: the exact 64-bit word).
 */
#include <R.h>
#include <Rinternals.h>
#include <R_ext/Rdynload.h>
#include <string.h>
#include "hat_trie_capi.h"

static void fin(SEXP p) { hat_trie *t = R_ExternalPtrAddr(p); if (t) { hat_free(t); R_ClearExternalPtr(p); } }

static hat_trie *get(SEXP p)
{
    hat_trie *t;
    if (TYPEOF(p) != EXTPTRSXP || !(t = R_ExternalPtrAddr(p))) Rf_error("HAT_trie is destroyed or not a HAT_trie");
    return t;
}

static void rc_error(int rc)
{
    if (rc == HAT_ENOMEM) Rf_error("HAT_trie: out of memory");
    if (rc == HAT_ETOOLONG) Rf_error("HAT_trie: key longer than %u bytes", HAT_MAX_KEY_LEN);
    Rf_error("HAT_trie: invalid argument");
}

static R_xlen_t nkeys(SEXP keys)
{
    if (TYPEOF(keys) != STRSXP && TYPEOF(keys) != VECSXP) Rf_error("keys must be a character vector or a list of raw vectors");
    return XLENGTH(keys);
}

/* Key i as (pointer, length), always in place (character strings and raw vectors). */
static const uint8_t *key_at(SEXP keys, R_xlen_t i, size_t *len)
{
    if (TYPEOF(keys) == STRSXP) {
        SEXP s = STRING_ELT(keys, i);
        if (s == NA_STRING) Rf_error("NA keys are not allowed");
        const char *c = Rf_translateCharUTF8(s);
        *len = strlen(c);
        return (const uint8_t *)c;
    }
    SEXP e = VECTOR_ELT(keys, i);
    if (TYPEOF(e) != RAWSXP) Rf_error("each key in a list must be a raw vector");
    *len = (size_t)XLENGTH(e);
    return RAW(e);                       /* used in place: the trie takes (pointer, length) */
}

static uint64_t payload_at(SEXP pl, R_xlen_t i)
{
    R_xlen_t n = XLENGTH(pl);
    if (n == 0) return 0;
    i %= n;                                   /* recycle */
    uint64_t w = 0;
    if (TYPEOF(pl) == REALSXP || TYPEOF(pl) == INTSXP) {
        double d = TYPEOF(pl) == REALSXP ? REAL(pl)[i] : (INTEGER(pl)[i] == NA_INTEGER ? R_NaN : (double)INTEGER(pl)[i]);
        if (!R_FINITE(d) || d < 0 || d != (double)(uint64_t)d || d > 9007199254740992.0)
            Rf_error("numeric payloads must be whole numbers in [0, 2^53]; use raw vectors for the full 64-bit word");
        return (uint64_t)d;
    }
    if (TYPEOF(pl) == STRSXP) {
        const char *c = Rf_translateCharUTF8(STRING_ELT(pl, i)); size_t l = strlen(c);
        if (l > 8) Rf_error("an 8-byte string payload may be at most 8 bytes");
        memcpy(&w, c, l); return w;
    }
    if (TYPEOF(pl) == VECSXP) {
        SEXP e = VECTOR_ELT(pl, i);
        if (TYPEOF(e) != RAWSXP || XLENGTH(e) > 8) Rf_error("raw payloads must be raw vectors of at most 8 bytes");
        memcpy(&w, RAW(e), (size_t)XLENGTH(e)); return w;
    }
    Rf_error("payload must be numeric, character (<= 8 bytes) or a list of raw vectors");
    return 0;
}

SEXP hat_r_init(SEXP hs, SEXP bl)
{
    hat_trie *t = hat_new((uint32_t)Rf_asInteger(hs), (uint32_t)Rf_asInteger(bl));
    if (!t) Rf_error("HAT_trie_init failed: hash_slots / bucket_size_lim out of range");
    SEXP p = PROTECT(R_MakeExternalPtr(t, R_NilValue, R_NilValue));
    R_RegisterCFinalizerEx(p, fin, TRUE);
    Rf_setAttrib(p, R_ClassSymbol, Rf_mkString("HAT_trie"));
    UNPROTECT(1);
    return p;
}

static SEXP write_op(SEXP ds, SEXP keys, SEXP pl, int update)
{
    hat_trie *t = get(ds); R_xlen_t n = nkeys(keys), i;
    SEXP out = PROTECT(Rf_allocVector(LGLSXP, n));
    for (i = 0; i < n; i++) {
        size_t len;
        const uint8_t *k = key_at(keys, i, &len);
        uint64_t p = payload_at(pl, i);
        int rc = update ? hat_update(t, k, len, p) : hat_insert(t, k, len, p);
        if (rc < 0) rc_error(rc);
        LOGICAL(out)[i] = rc;
    }
    UNPROTECT(1);
    return out;
}
SEXP hat_r_insert(SEXP ds, SEXP keys, SEXP pl) { return write_op(ds, keys, pl, 0); }
SEXP hat_r_update(SEXP ds, SEXP keys, SEXP pl) { return write_op(ds, keys, pl, 1); }

SEXP hat_r_remove(SEXP ds, SEXP keys)
{
    hat_trie *t = get(ds); R_xlen_t n = nkeys(keys), i;
    SEXP out = PROTECT(Rf_allocVector(LGLSXP, n));
    for (i = 0; i < n; i++) {
        size_t len;
        const uint8_t *k = key_at(keys, i, &len);
        int rc = hat_remove(t, k, len);
        if (rc < 0) rc_error(rc);
        LOGICAL(out)[i] = rc;
    }
    UNPROTECT(1);
    return out;
}

/* as_raw = FALSE: numeric vector (NA when absent; error above 2^53).  as_raw = TRUE: list of raw(8) (NULL when absent). */
SEXP hat_r_search(SEXP ds, SEXP keys, SEXP as_raw)
{
    hat_trie *t = get(ds); R_xlen_t n = nkeys(keys), i; int raw = Rf_asLogical(as_raw);
    SEXP out = PROTECT(raw ? Rf_allocVector(VECSXP, n) : Rf_allocVector(REALSXP, n));
    for (i = 0; i < n; i++) {
        size_t len; uint64_t v = 0;
        const uint8_t *k = key_at(keys, i, &len);
        int rc = hat_search(t, k, len, &v);
        if (rc < 0) rc_error(rc);
        if (raw) {
            if (rc) { SEXP r = Rf_allocVector(RAWSXP, 8); SET_VECTOR_ELT(out, i, r); memcpy(RAW(r), &v, 8); }
        } else if (!rc) REAL(out)[i] = NA_REAL;
        else if (v > 9007199254740992ULL) Rf_error("payload above 2^53 cannot be returned as numeric; use as = \"raw\"");
        else REAL(out)[i] = (double)v;
    }
    UNPROTECT(1);
    return out;
}

static const char *STAT_NAMES[] = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
    "num_tries", "max_trie_depth"};

SEXP hat_r_get_stats(SEXP ds)
{
    hat_trie *t = get(ds); hat_stats st; const uint64_t *v = (const uint64_t *)&st; size_t i, ns = sizeof STAT_NAMES / sizeof *STAT_NAMES;
    if (hat_get_stats(t, &st) < 0) rc_error(HAT_EINVAL);
    SEXP out = PROTECT(Rf_allocVector(VECSXP, (R_xlen_t)ns + 2)), names = PROTECT(Rf_allocVector(STRSXP, (R_xlen_t)ns + 2));
    for (i = 0; i < ns; i++) { SET_VECTOR_ELT(out, i, Rf_ScalarReal((double)v[i])); SET_STRING_ELT(names, i, Rf_mkChar(STAT_NAMES[i])); }
    SET_VECTOR_ELT(out, ns, Rf_mkString(st.allocator)); SET_STRING_ELT(names, ns, Rf_mkChar("allocator"));
    SET_VECTOR_ELT(out, ns + 1, Rf_mkString(st.SIMD_details)); SET_STRING_ELT(names, ns + 1, Rf_mkChar("SIMD_details"));
    Rf_setAttrib(out, R_NamesSymbol, names);
    UNPROTECT(2);
    return out;
}

SEXP hat_r_get_version(SEXP ds)
{
    char buf[4096];
    hat_version(get(ds), buf, sizeof buf);
    return Rf_mkString(buf);
}

SEXP hat_r_destroy(SEXP ds)
{
    hat_trie *t;
    if (TYPEOF(ds) != EXTPTRSXP) Rf_error("not a HAT_trie");
    t = R_ExternalPtrAddr(ds);
    if (!t) return Rf_ScalarReal(NA_REAL);          /* already destroyed */
    double depth = (double)hat_free(t);
    R_ClearExternalPtr(ds);
    return Rf_ScalarReal(depth);
}

static const R_CallMethodDef calls[] = {
    {"hat_r_init", (DL_FUNC)&hat_r_init, 2}, {"hat_r_insert", (DL_FUNC)&hat_r_insert, 3},
    {"hat_r_update", (DL_FUNC)&hat_r_update, 3}, {"hat_r_remove", (DL_FUNC)&hat_r_remove, 2},
    {"hat_r_search", (DL_FUNC)&hat_r_search, 3}, {"hat_r_get_stats", (DL_FUNC)&hat_r_get_stats, 1},
    {"hat_r_get_version", (DL_FUNC)&hat_r_get_version, 1}, {"hat_r_destroy", (DL_FUNC)&hat_r_destroy, 1},
    {NULL, NULL, 0}
};

void R_init_HAT_trie(DllInfo *dll)
{
    R_registerRoutines(dll, NULL, calls, NULL, NULL);
    R_useDynamicSymbols(dll, FALSE);
}
