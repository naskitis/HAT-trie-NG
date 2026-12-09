/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_node.c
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
 * Node-API addon (plain C, no node-gyp/node-addon-api): flat functions over the hat_* C API. The trie handle is a
 * napi_external that bindings/node/index.js keeps in a private field of its HAT_trie class and passes as the first
 * argument. (Reading an external is much cheaper than napi_unwrap on a class instance, which cost ~35 ns per call.)
 * Strings are converted straight into a stack buffer (one conversion, no heap allocation); Buffer and Uint8Array keys
 * are passed in place with no copy. The C sources are compiled in, so there is no separate shared library.
 */
#include <node_api.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "hat_trie_capi.h"

typedef struct { hat_trie *t; } Obj;

#define KEYBUF (HAT_MAX_KEY_LEN + 2)

static const char *STAT_NAMES[] = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
    "num_tries", "max_trie_depth"};

static void finalize(napi_env env, void *data, void *hint)
{
    Obj *o = data;
    (void)env; (void)hint;
    if (o->t) hat_free(o->t);
    free(o);
}

static napi_value throw_range(napi_env env, const char *m) { napi_throw_range_error(env, NULL, m); return NULL; }
static napi_value throw_type(napi_env env, const char *m) { napi_throw_type_error(env, NULL, m); return NULL; }

static napi_value rc_error(napi_env env, int rc)
{
    if (rc == HAT_ENOMEM) { napi_throw_error(env, NULL, "HAT_trie: out of memory"); return NULL; }
    if (rc == HAT_ETOOLONG) return throw_range(env, "HAT_trie: key longer than 32767 bytes");
    return throw_type(env, "HAT_trie: invalid argument");
}

/* A key: a string (UTF-8, converted into buf) or a Buffer/Uint8Array (used in place, no copy). Returns 0, or -1
 * with a JS exception pending. The trie takes (pointer, length), so no terminator is involved. */
static int get_key(napi_env env, napi_value v, char *buf, const uint8_t **key, size_t *len)
{
    napi_valuetype ty;
    void *data; size_t n;
    if (napi_typeof(env, v, &ty) != napi_ok) return -1;
    if (ty == napi_string) {
        if (napi_get_value_string_utf8(env, v, buf, KEYBUF, len) != napi_ok) return -1;
        if (*len > HAT_MAX_KEY_LEN) { throw_range(env, "HAT_trie: key longer than 32767 bytes"); return -1; }
        *key = (const uint8_t *)buf;
        return 0;
    }
    /* napi_get_buffer_info accepts Buffer and any Uint8Array */
    if (napi_get_buffer_info(env, v, &data, &n) != napi_ok) { throw_type(env, "HAT_trie: key must be a string, Buffer or Uint8Array"); return -1; }
    if (n > HAT_MAX_KEY_LEN) { throw_range(env, "HAT_trie: key longer than 32767 bytes"); return -1; }
    *key = data; *len = n;
    return 0;
}

/* A payload word: BigInt or integer Number (0..2^64-1), null/undefined (NULL), string or Uint8Array of at most
 * 8 bytes (an 8-byte string, zero-padded, native byte order). */
static int get_payload(napi_env env, napi_value v, uint64_t *out)
{
    napi_valuetype ty;
    if (!v) { *out = 0; return 0; }
    if (napi_typeof(env, v, &ty) != napi_ok) return -1;
    if (ty == napi_undefined || ty == napi_null) { *out = 0; return 0; }
    if (ty == napi_bigint) {
        bool lossless;
        if (napi_get_value_bigint_uint64(env, v, out, &lossless) != napi_ok) return -1;
        if (!lossless) { throw_range(env, "payload must fit in an unsigned 64-bit integer"); return -1; }
        return 0;
    }
    if (ty == napi_number) {
        double d;
        napi_get_value_double(env, v, &d);
        if (!(d >= 0) || d != (double)(uint64_t)d || d > 9007199254740991.0) {
            throw_range(env, "payload Number must be a non-negative safe integer (use a BigInt above 2**53)"); return -1;
        }
        *out = (uint64_t)d; return 0;
    }
    if (ty == napi_string) {
        char b[18]; size_t n = 0; uint64_t w = 0;
        napi_get_value_string_utf8(env, v, b, sizeof b, &n);
        if (n > 8) { throw_range(env, "an 8-byte string payload may be at most 8 bytes"); return -1; }
        memcpy(&w, b, n); *out = w; return 0;
    }
    bool is_ta = false;
    napi_is_typedarray(env, v, &is_ta);
    if (is_ta) {
        napi_typedarray_type tt; size_t n, off; void *data; napi_value ab; uint64_t w = 0;
        napi_get_typedarray_info(env, v, &tt, &n, &data, &ab, &off);
        if (n > 8) { throw_range(env, "an 8-byte string payload may be at most 8 bytes"); return -1; }
        memcpy(&w, data, n); *out = w; return 0;
    }
    throw_type(env, "payload must be a BigInt, Number, string or Uint8Array");
    return -1;
}

/* The trie handle: a napi_external created by create(), passed as argv[0]. */
static int get_obj(napi_env env, napi_value v, Obj **o)
{
    void *p;
    if (napi_get_value_external(env, v, &p) != napi_ok || !p) { throw_type(env, "not a HAT_trie"); return -1; }
    *o = p;
    if (!(*o)->t) { napi_throw_error(env, NULL, "HAT_trie is destroyed"); return -1; }
    return 0;
}

/* create({ hash_slots, bucket_size_lim }) -> handle. Missing / 0 selects the library defaults. */
static napi_value f_create(napi_env env, napi_callback_info info)
{
    size_t argc = 1; napi_value argv[1], r; uint32_t hs = 0, bl = 0; Obj *o;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (argc >= 1) {
        napi_valuetype ty; napi_value p; bool has;
        napi_typeof(env, argv[0], &ty);
        if (ty == napi_object) {
            napi_has_named_property(env, argv[0], "hash_slots", &has);
            if (has) { napi_get_named_property(env, argv[0], "hash_slots", &p); napi_get_value_uint32(env, p, &hs); }
            napi_has_named_property(env, argv[0], "bucket_size_lim", &has);
            if (has) { napi_get_named_property(env, argv[0], "bucket_size_lim", &p); napi_get_value_uint32(env, p, &bl); }
        }
    }
    o = calloc(1, sizeof *o);
    if (!o) { napi_throw_error(env, NULL, "HAT_trie: out of memory"); return NULL; }
    o->t = hat_new(hs, bl);
    if (!o->t) { free(o); return throw_range(env, "HAT_trie_init failed: hash_slots / bucket_size_lim out of range"); }
    if (napi_create_external(env, o, finalize, NULL, &r) != napi_ok) { hat_free(o->t); free(o); return NULL; }
    return r;
}

/* insert(handle, key, payload) / update(handle, key, payload): payload undefined or null is 0 */
static napi_value write_op(napi_env env, napi_callback_info info, int update)
{
    size_t argc = 3; napi_value argv[3], r; Obj *o; char buf[KEYBUF]; const uint8_t *key; size_t len; uint64_t p = 0; int rc;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (get_obj(env, argv[0], &o) || get_key(env, argv[1], buf, &key, &len)) return NULL;
    if (get_payload(env, argv[2], &p)) return NULL;
    rc = update ? hat_update(o->t, key, len, p) : hat_insert(o->t, key, len, p);
    if (rc < 0) return rc_error(env, rc);
    napi_get_boolean(env, rc == 1, &r);
    return r;
}
static napi_value m_insert(napi_env env, napi_callback_info info) { return write_op(env, info, 0); }
static napi_value m_update(napi_env env, napi_callback_info info) { return write_op(env, info, 1); }

static napi_value m_remove(napi_env env, napi_callback_info info)
{
    size_t argc = 2; napi_value argv[2], r; Obj *o; char buf[KEYBUF]; const uint8_t *key; size_t len; int rc;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (get_obj(env, argv[0], &o) || get_key(env, argv[1], buf, &key, &len)) return NULL;
    rc = hat_remove(o->t, key, len);
    if (rc < 0) return rc_error(env, rc);
    napi_get_boolean(env, rc == 1, &r);
    return r;
}

static napi_value m_search(napi_env env, napi_callback_info info)
{
    size_t argc = 2; napi_value argv[2], r; Obj *o; char buf[KEYBUF]; const uint8_t *key; size_t len; uint64_t v = 0; int rc;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (get_obj(env, argv[0], &o) || get_key(env, argv[1], buf, &key, &len)) return NULL;
    rc = hat_search(o->t, key, len, &v);
    if (rc < 0) return rc_error(env, rc);
    if (rc == 0) return NULL;            /* undefined */
    napi_create_bigint_uint64(env, v, &r);
    return r;
}

/* search_number(handle, key) -> Number | undefined: like search() but returns a Number (no BigInt allocation); throws a
 * RangeError if the payload word is above 2**53 - 1. */
static napi_value m_search_number(napi_env env, napi_callback_info info)
{
    size_t argc = 2; napi_value argv[2], r; Obj *o; char buf[KEYBUF]; const uint8_t *key; size_t len; uint64_t v = 0; int rc;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (get_obj(env, argv[0], &o) || get_key(env, argv[1], buf, &key, &len)) return NULL;
    rc = hat_search(o->t, key, len, &v);
    if (rc < 0) return rc_error(env, rc);
    if (rc == 0) return NULL;
    if (v > 9007199254740991ULL) return throw_range(env, "payload above 2**53 - 1: use search() (BigInt)");
    napi_create_double(env, (double)v, &r);
    return r;
}

static napi_value m_get_stats(napi_env env, napi_callback_info info)
{
    size_t argc = 1; napi_value argv[1], obj, x; Obj *o; hat_stats st; const uint64_t *v = (const uint64_t *)&st; size_t i;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (get_obj(env, argv[0], &o)) return NULL;
    if (hat_get_stats(o->t, &st) < 0) return rc_error(env, HAT_EINVAL);
    napi_create_object(env, &obj);
    for (i = 0; i < sizeof STAT_NAMES / sizeof *STAT_NAMES; i++) {
        napi_create_double(env, (double)v[i], &x);
        napi_set_named_property(env, obj, STAT_NAMES[i], x);
    }
    napi_create_string_utf8(env, st.allocator, NAPI_AUTO_LENGTH, &x);
    napi_set_named_property(env, obj, "allocator", x);
    napi_create_string_utf8(env, st.SIMD_details, NAPI_AUTO_LENGTH, &x);
    napi_set_named_property(env, obj, "SIMD_details", x);
    return obj;
}

static napi_value m_get_version(napi_env env, napi_callback_info info)
{
    size_t argc = 1; napi_value argv[1], r; Obj *o; char buf[4096];
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (get_obj(env, argv[0], &o)) return NULL;
    hat_version(o->t, buf, sizeof buf);
    napi_create_string_utf8(env, buf, NAPI_AUTO_LENGTH, &r);
    return r;
}

static napi_value m_destroy(napi_env env, napi_callback_info info)
{
    size_t argc = 1; napi_value argv[1], r; void *p; Obj *o; uint64_t depth;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (napi_get_value_external(env, argv[0], &p) != napi_ok || !p) return throw_type(env, "not a HAT_trie");
    o = p;
    if (!o->t) return NULL;                       /* undefined: already destroyed */
    depth = hat_free(o->t);
    o->t = NULL;
    napi_create_double(env, (double)depth, &r);
    return r;
}

/* ---- payload helpers ----------------------------------------------------------------------------------------- */
static napi_value f_payload_to_bytes(napi_env env, napi_callback_info info)
{
    size_t argc = 1; napi_value argv[1], r; uint64_t p; void *data;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (argc < 1 || get_payload(env, argv[0], &p)) return NULL;
    napi_create_buffer_copy(env, 8, &p, &data, &r);
    return r;
}

static napi_value f_payload_from_pointer(napi_env env, napi_callback_info info)
{
    size_t argc = 1; napi_value argv[1], r; void *data = NULL; size_t n; bool is_buf = false, is_ta = false;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (argc < 1) return throw_type(env, "payload_from_pointer(bufferOrTypedArray)");
    napi_is_buffer(env, argv[0], &is_buf);
    napi_is_typedarray(env, argv[0], &is_ta);
    if (is_buf) napi_get_buffer_info(env, argv[0], &data, &n);
    else if (is_ta) { napi_typedarray_type tt; napi_value ab; size_t off; napi_get_typedarray_info(env, argv[0], &tt, &n, &data, &ab, &off); }
    else return throw_type(env, "payload_from_pointer expects a Buffer or typed array");
    napi_create_bigint_uint64(env, (uint64_t)(uintptr_t)data, &r);
    return r;
}

static napi_value f_payload_to_view(napi_env env, napi_callback_info info)
{
    size_t argc = 2; napi_value argv[2], r; uint64_t p; double len;
    napi_get_cb_info(env, info, &argc, argv, NULL, NULL);
    if (argc < 2 || get_payload(env, argv[0], &p)) return NULL;
    napi_get_value_double(env, argv[1], &len);
    if (napi_create_external_buffer(env, (size_t)len, (void *)(uintptr_t)p, NULL, NULL, &r) != napi_ok) return throw_type(env, "payload_to_view: cannot create an external buffer");
    return r;
}

static napi_value init(napi_env env, napi_value exports)
{
    napi_property_descriptor fns[] = {
        {"create", NULL, f_create, NULL, NULL, NULL, napi_default, NULL},
        {"insert", NULL, m_insert, NULL, NULL, NULL, napi_default, NULL},
        {"update", NULL, m_update, NULL, NULL, NULL, napi_default, NULL},
        {"remove", NULL, m_remove, NULL, NULL, NULL, napi_default, NULL},
        {"search", NULL, m_search, NULL, NULL, NULL, napi_default, NULL},
        {"search_number", NULL, m_search_number, NULL, NULL, NULL, napi_default, NULL},
        {"get_stats", NULL, m_get_stats, NULL, NULL, NULL, napi_default, NULL},
        {"version", NULL, m_get_version, NULL, NULL, NULL, napi_default, NULL},
        {"destroy", NULL, m_destroy, NULL, NULL, NULL, napi_default, NULL},
        {"payload_to_bytes", NULL, f_payload_to_bytes, NULL, NULL, NULL, napi_default, NULL},
        {"payload_from_pointer", NULL, f_payload_from_pointer, NULL, NULL, NULL, napi_default, NULL},
        {"payload_to_view", NULL, f_payload_to_view, NULL, NULL, NULL, napi_default, NULL},
    };
    napi_define_properties(env, exports, sizeof fns / sizeof *fns, fns);
    return exports;
}

NAPI_MODULE(hat_trie_node, init)
