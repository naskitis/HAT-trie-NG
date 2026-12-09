/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_nif.c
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
 * Erlang/Elixir NIF over the hat_* C API. Each trie is an Erlang resource (garbage-collected, destructor
 * frees it). BEAM processes may call the same handle from different schedulers, so each handle has a readers/writers
 * lock (an ErlNifRWLock):
 *
 *   thread-safe build (default): every operation takes the SHARED lock, because the C layer already makes inserts,
 *     updates and removes exclusive and lets searches run in parallel. Only destroy() takes the EXCLUSIVE lock, which
 *     waits for the calls in flight before the trie is freed. So searches from different processes run in parallel.
 *   single-threaded build (HAT_CAPI_SINGLE_THREADED, no locks in the C layer): every operation takes the EXCLUSIVE
 *     lock, so this lock is the only thing keeping the trie single-threaded.
 *
 * Keys are passed in place (the binary's data pointer and size are valid for the duration of the call).
 */
#include <erl_nif.h>
#include <string.h>
#include "hat_trie_options.h"
#include "hat_trie_capi.h"

typedef struct {
    hat_trie *t;
    ErlNifRWLock *lock;
} trie_res;

#ifdef HAT_CAPI_SINGLE_THREADED
  #define OP_LOCK(r)   enif_rwlock_rwlock((r)->lock)
  #define OP_UNLOCK(r) enif_rwlock_rwunlock((r)->lock)
#else
  #define OP_LOCK(r)   enif_rwlock_rlock((r)->lock)
  #define OP_UNLOCK(r) enif_rwlock_runlock((r)->lock)
#endif

static ErlNifResourceType *RES;
static ERL_NIF_TERM A_ok, A_error, A_true, A_false, A_nil, A_destroyed, A_key_too_long, A_invalid_arg, A_init_failed, A_oom;

static void res_dtor(ErlNifEnv *env, void *obj)
{
    trie_res *r = obj;
    (void)env;
    if (r->t) hat_free(r->t);
    if (r->lock) enif_rwlock_destroy(r->lock);
}

static int load(ErlNifEnv *env, void **priv, ERL_NIF_TERM info)
{
    (void)priv; (void)info;
    RES = enif_open_resource_type(env, NULL, "hat_trie", res_dtor, ERL_NIF_RT_CREATE, NULL);
    if (!RES) return 1;
    A_ok = enif_make_atom(env, "ok");               A_error = enif_make_atom(env, "error");
    A_true = enif_make_atom(env, "true");           A_false = enif_make_atom(env, "false");
    A_nil = enif_make_atom(env, "nil");             A_destroyed = enif_make_atom(env, "destroyed");
    A_key_too_long = enif_make_atom(env, "key_too_long");   A_invalid_arg = enif_make_atom(env, "invalid_argument");
    A_init_failed = enif_make_atom(env, "init_failed");     A_oom = enif_make_atom(env, "out_of_memory");
    return 0;
}

static ERL_NIF_TERM err(ErlNifEnv *env, ERL_NIF_TERM reason) { return enif_make_tuple2(env, A_error, reason); }

static ERL_NIF_TERM rc_error(ErlNifEnv *env, int rc)
{
    return err(env, rc == HAT_ETOOLONG ? A_key_too_long : rc == HAT_ENOMEM ? A_oom : A_invalid_arg);
}

/* An 8-byte payload word: an unsigned integer 0..2^64-1, or a binary of at most 8 bytes (an 8-byte string,
 * zero-padded, in native byte order). */
static int get_payload(ErlNifEnv *env, ERL_NIF_TERM t, uint64_t *out)
{
    ErlNifUInt64 v;
    ErlNifBinary b;
    if (enif_get_uint64(env, t, &v)) { *out = v; return 1; }
    if (enif_inspect_binary(env, t, &b) && b.size <= 8) {
        uint64_t w = 0;
        memcpy(&w, b.data, b.size);
        *out = w;
        return 1;
    }
    return 0;
}

static int get_trie(ErlNifEnv *env, ERL_NIF_TERM t, trie_res **r) { return enif_get_resource(env, t, RES, (void **)r); }

/* new(hash_slots, bucket_size_lim) -> {:ok, ref} | {:error, :init_failed} */
static ERL_NIF_TERM nif_new(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[])
{
    unsigned hs, bl;
    trie_res *r;
    ERL_NIF_TERM ref;
    (void)argc;
    if (!enif_get_uint(env, argv[0], &hs) || !enif_get_uint(env, argv[1], &bl)) return enif_make_badarg(env);
    r = enif_alloc_resource(RES, sizeof *r);
    if (!r) return err(env, A_oom);
    memset(r, 0, sizeof *r);
    r->lock = enif_rwlock_create("hat_trie");
    r->t = hat_new(hs, bl);
    if (!r->t || !r->lock) { enif_release_resource(r); return err(env, A_init_failed); }
    ref = enif_make_resource(env, r);
    enif_release_resource(r);
    return enif_make_tuple2(env, A_ok, ref);
}

/* insert/update(ref, key, payload) -> true | false | {:error, reason} */
static ERL_NIF_TERM write_op(ErlNifEnv *env, const ERL_NIF_TERM argv[], int update)
{
    trie_res *r; ErlNifBinary k; uint64_t p; int rc;
    if (!get_trie(env, argv[0], &r) || !enif_inspect_binary(env, argv[1], &k) || !get_payload(env, argv[2], &p))
        return enif_make_badarg(env);
    OP_LOCK(r);
    if (!r->t) { OP_UNLOCK(r); return err(env, A_destroyed); }
    rc = update ? hat_update(r->t, k.data, k.size, p) : hat_insert(r->t, k.data, k.size, p);
    OP_UNLOCK(r);
    return rc < 0 ? rc_error(env, rc) : rc ? A_true : A_false;
}
static ERL_NIF_TERM nif_insert(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) { (void)argc; return write_op(env, argv, 0); }
static ERL_NIF_TERM nif_update(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[]) { (void)argc; return write_op(env, argv, 1); }

static ERL_NIF_TERM nif_remove(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[])
{
    trie_res *r; ErlNifBinary k; int rc;
    (void)argc;
    if (!get_trie(env, argv[0], &r) || !enif_inspect_binary(env, argv[1], &k)) return enif_make_badarg(env);
    OP_LOCK(r);
    if (!r->t) { OP_UNLOCK(r); return err(env, A_destroyed); }
    rc = hat_remove(r->t, k.data, k.size);
    OP_UNLOCK(r);
    return rc < 0 ? rc_error(env, rc) : rc ? A_true : A_false;
}

/* search(ref, key) -> payload (integer) | nil | {:error, reason} */
static ERL_NIF_TERM nif_search(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[])
{
    trie_res *r; ErlNifBinary k; uint64_t v = 0; int rc;
    (void)argc;
    if (!get_trie(env, argv[0], &r) || !enif_inspect_binary(env, argv[1], &k)) return enif_make_badarg(env);
    OP_LOCK(r);
    if (!r->t) { OP_UNLOCK(r); return err(env, A_destroyed); }
    rc = hat_search(r->t, k.data, k.size, &v);
    OP_UNLOCK(r);
    return rc < 0 ? rc_error(env, rc) : rc ? enif_make_uint64(env, v) : A_nil;
}

static const char *U64_NAMES[] = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
    "num_tries", "max_trie_depth"};

static ERL_NIF_TERM text(ErlNifEnv *env, const char *s)
{
    ERL_NIF_TERM bin;
    size_t n = strlen(s);
    unsigned char *p = enif_make_new_binary(env, n, &bin);
    memcpy(p, s, n);
    return bin;
}

/* get_stats(ref) -> map | {:error, reason} */
static ERL_NIF_TERM nif_get_stats(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[])
{
    trie_res *r; hat_stats s; int rc; size_t i;
    ERL_NIF_TERM m = enif_make_new_map(env);
    const uint64_t *v = (const uint64_t *)&s;
    (void)argc;
    if (!get_trie(env, argv[0], &r)) return enif_make_badarg(env);
    OP_LOCK(r);
    if (!r->t) { OP_UNLOCK(r); return err(env, A_destroyed); }
    rc = hat_get_stats(r->t, &s);
    OP_UNLOCK(r);
    if (rc < 0) return rc_error(env, rc);
    for (i = 0; i < sizeof U64_NAMES / sizeof *U64_NAMES; i++)
        enif_make_map_put(env, m, enif_make_atom(env, U64_NAMES[i]), enif_make_uint64(env, v[i]), &m);
    enif_make_map_put(env, m, enif_make_atom(env, "allocator"), text(env, s.allocator), &m);
    enif_make_map_put(env, m, enif_make_atom(env, "SIMD_details"), text(env, s.SIMD_details), &m);
    return m;
}

/* get_version(ref) -> binary | {:error, reason} */
static ERL_NIF_TERM nif_get_version(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[])
{
    trie_res *r; char buf[4096];
    (void)argc;
    if (!get_trie(env, argv[0], &r)) return enif_make_badarg(env);
    OP_LOCK(r);
    if (!r->t) { OP_UNLOCK(r); return err(env, A_destroyed); }
    hat_version(r->t, buf, sizeof buf);
    OP_UNLOCK(r);
    return text(env, buf);
}

/* destroy(ref) -> max_trie_depth | {:error, :destroyed} */
static ERL_NIF_TERM nif_destroy(ErlNifEnv *env, int argc, const ERL_NIF_TERM argv[])
{
    trie_res *r; uint64_t depth;
    (void)argc;
    if (!get_trie(env, argv[0], &r)) return enif_make_badarg(env);
    enif_rwlock_rwlock(r->lock);
    if (!r->t) { enif_rwlock_rwunlock(r->lock); return err(env, A_destroyed); }
    depth = hat_free(r->t);
    r->t = NULL;
    enif_rwlock_rwunlock(r->lock);
    return enif_make_uint64(env, depth);
}

static ErlNifFunc funcs[] = {
    {"nif_new", 2, nif_new, 0},       {"nif_insert", 3, nif_insert, 0},     {"nif_update", 3, nif_update, 0},
    {"nif_remove", 2, nif_remove, 0}, {"nif_search", 2, nif_search, 0},     {"nif_get_stats", 1, nif_get_stats, 0},
    {"nif_get_version", 1, nif_get_version, 0}, {"nif_destroy", 1, nif_destroy, 0},
};

ERL_NIF_INIT(Elixir.HAT_trie, funcs, load, NULL, NULL, NULL)
