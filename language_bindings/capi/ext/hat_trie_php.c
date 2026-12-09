/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_php.c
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
 * PHP extension: the HAT_trie class implemented directly over the hat_* C API. Keys are passed in place
 * (pointer + length), with no copy. The C sources are compiled in.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif
#include "php.h"
#include "zend_exceptions.h"
#include "ext/spl/spl_exceptions.h"
#include "ext/standard/info.h"
#include "hat_trie_capi.h"

typedef struct { hat_trie *t; zend_object std; } hat_obj;

static zend_class_entry *hat_ce;
static zend_object_handlers hat_handlers;

static inline hat_obj *obj_of(zend_object *o) { return (hat_obj *)((char *)o - XtOffsetOf(hat_obj, std)); }
#define THIS obj_of(Z_OBJ_P(ZEND_THIS))

static zend_object *hat_create(zend_class_entry *ce)
{
    hat_obj *o = zend_object_alloc(sizeof(hat_obj), ce);
    zend_object_std_init(&o->std, ce);
    object_properties_init(&o->std, ce);
    o->std.handlers = &hat_handlers;
    return &o->std;
}

static void hat_free_obj(zend_object *zo)
{
    hat_obj *o = obj_of(zo);
    if (o->t) { hat_free(o->t); o->t = NULL; }
    zend_object_std_dtor(zo);
}

static int live(hat_obj *o)
{
    if (!o->t) { zend_throw_exception(zend_ce_exception, "HAT_trie is destroyed", 0); return 0; }
    return 1;
}

static void throw_rc(int rc)
{
    if (rc == HAT_ENOMEM) zend_throw_exception(spl_ce_RuntimeException, "HAT_trie: out of memory", 0);
    else if (rc == HAT_ETOOLONG) zend_throw_exception_ex(spl_ce_LengthException, 0, "HAT_trie: key longer than %u bytes", HAT_MAX_KEY_LEN);
    else zend_throw_exception(spl_ce_InvalidArgumentException, "HAT_trie: invalid argument", 0);
}

/* An 8-byte payload word: an int (the raw 64-bit word), null, or a string of at most 8 bytes (zero-padded,
 * native byte order). For a pointer pass its address as an int. */
static int get_payload(zval *z, uint64_t *out)
{
    if (!z || Z_TYPE_P(z) == IS_NULL) { *out = 0; return 0; }
    if (Z_TYPE_P(z) == IS_LONG) { *out = (uint64_t)Z_LVAL_P(z); return 0; }
    if (Z_TYPE_P(z) == IS_STRING) {
        uint64_t w = 0;
        if (Z_STRLEN_P(z) > 8) { zend_throw_exception(spl_ce_LengthException, "an 8-byte string payload may be at most 8 bytes", 0); return -1; }
        memcpy(&w, Z_STRVAL_P(z), Z_STRLEN_P(z));
        *out = w; return 0;
    }
    zend_type_error("payload must be int, string (at most 8 bytes) or null; pass a pointer as its integer address");
    return -1;
}

ZEND_BEGIN_ARG_INFO_EX(ai_construct, 0, 0, 0)
    ZEND_ARG_TYPE_INFO(0, hash_slots, IS_LONG, 0)
    ZEND_ARG_TYPE_INFO(0, bucket_size_lim, IS_LONG, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_insert, 0, 1, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, key, IS_STRING, 0)
    ZEND_ARG_INFO_WITH_DEFAULT_VALUE(0, payload, "0")
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_update, 0, 2, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, key, IS_STRING, 0)
    ZEND_ARG_INFO(0, payload)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_remove, 0, 1, _IS_BOOL, 0)
    ZEND_ARG_TYPE_INFO(0, key, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_search, 0, 1, IS_LONG, 1)
    ZEND_ARG_TYPE_INFO(0, key, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_array, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_string, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_destroy, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_p2b, 0, 1, IS_STRING, 0)
    ZEND_ARG_TYPE_INFO(0, payload, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(HAT_trie, __construct)
{
    zend_long hs = 0, bl = 0;
    hat_obj *o = THIS;
    ZEND_PARSE_PARAMETERS_START(0, 2)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(hs)
        Z_PARAM_LONG(bl)
    ZEND_PARSE_PARAMETERS_END();
    if (hs < 0 || hs > 0xFFFFFFFFL || bl < 0 || bl > 0xFFFFFFFFL) { zend_throw_exception(spl_ce_InvalidArgumentException, "HAT_trie_init failed: hash_slots / bucket_size_lim out of range", 0); RETURN_THROWS(); }
    if (o->t) { hat_free(o->t); o->t = NULL; }
    o->t = hat_new((uint32_t)hs, (uint32_t)bl);
    if (!o->t) zend_throw_exception(spl_ce_InvalidArgumentException, "HAT_trie_init failed: hash_slots / bucket_size_lim out of range", 0);
}

static void write_op(INTERNAL_FUNCTION_PARAMETERS, int update)
{
    zend_string *key; zval *pz = NULL; uint64_t p = 0; hat_obj *o = THIS; int rc;
    ZEND_PARSE_PARAMETERS_START(1, 2)
        Z_PARAM_STR(key)
        Z_PARAM_OPTIONAL
        Z_PARAM_ZVAL(pz)
    ZEND_PARSE_PARAMETERS_END();
    if (update && !pz) { zend_argument_count_error("HAT_trie::update() expects exactly 2 arguments, 1 given"); RETURN_THROWS(); }
    if (!live(o) || get_payload(pz, &p)) RETURN_THROWS();
    rc = update ? hat_update(o->t, (const uint8_t *)ZSTR_VAL(key), ZSTR_LEN(key), p)
                : hat_insert(o->t, (const uint8_t *)ZSTR_VAL(key), ZSTR_LEN(key), p);
    if (rc < 0) { throw_rc(rc); RETURN_THROWS(); }
    RETURN_BOOL(rc == 1);
}
PHP_METHOD(HAT_trie, insert) { write_op(INTERNAL_FUNCTION_PARAM_PASSTHRU, 0); }
PHP_METHOD(HAT_trie, update) { write_op(INTERNAL_FUNCTION_PARAM_PASSTHRU, 1); }

PHP_METHOD(HAT_trie, remove)
{
    zend_string *key; hat_obj *o = THIS; int rc;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_STR(key)
    ZEND_PARSE_PARAMETERS_END();
    if (!live(o)) RETURN_THROWS();
    rc = hat_remove(o->t, (const uint8_t *)ZSTR_VAL(key), ZSTR_LEN(key));
    if (rc < 0) { throw_rc(rc); RETURN_THROWS(); }
    RETURN_BOOL(rc == 1);
}

PHP_METHOD(HAT_trie, search)
{
    zend_string *key; hat_obj *o = THIS; uint64_t v = 0; int rc;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_STR(key)
    ZEND_PARSE_PARAMETERS_END();
    if (!live(o)) RETURN_THROWS();
    rc = hat_search(o->t, (const uint8_t *)ZSTR_VAL(key), ZSTR_LEN(key), &v);
    if (rc < 0) { throw_rc(rc); RETURN_THROWS(); }
    if (rc == 0) RETURN_NULL();
    RETURN_LONG((zend_long)v);
}

static const char *STAT_NAMES[] = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
    "num_tries", "max_trie_depth"};

PHP_METHOD(HAT_trie, get_stats)
{
    hat_obj *o = THIS; hat_stats st; const uint64_t *v = (const uint64_t *)&st; size_t i;
    ZEND_PARSE_PARAMETERS_NONE();
    if (!live(o)) RETURN_THROWS();
    if (hat_get_stats(o->t, &st) < 0) { throw_rc(HAT_EINVAL); RETURN_THROWS(); }
    array_init(return_value);
    for (i = 0; i < sizeof STAT_NAMES / sizeof *STAT_NAMES; i++) add_assoc_long(return_value, STAT_NAMES[i], (zend_long)v[i]);
    add_assoc_string(return_value, "allocator", st.allocator);
    add_assoc_string(return_value, "SIMD_details", st.SIMD_details);
}

PHP_METHOD(HAT_trie, version)
{
    hat_obj *o = THIS; char buf[4096];
    ZEND_PARSE_PARAMETERS_NONE();
    if (!live(o)) RETURN_THROWS();
    hat_version(o->t, buf, sizeof buf);
    RETURN_STRING(buf);
}

PHP_METHOD(HAT_trie, destroy)
{
    hat_obj *o = THIS; uint64_t depth;
    ZEND_PARSE_PARAMETERS_NONE();
    if (!o->t) RETURN_NULL();
    depth = hat_free(o->t);
    o->t = NULL;
    RETURN_LONG((zend_long)depth);
}

PHP_METHOD(HAT_trie, payload_to_bytes)
{
    zend_long p;
    uint64_t w;
    ZEND_PARSE_PARAMETERS_START(1, 1)
        Z_PARAM_LONG(p)
    ZEND_PARSE_PARAMETERS_END();
    w = (uint64_t)p;
    RETURN_STRINGL((const char *)&w, 8);
}

static const zend_function_entry methods[] = {
    PHP_ME(HAT_trie, __construct, ai_construct, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, insert, ai_insert, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, update, ai_update, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, remove, ai_remove, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, search, ai_search, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, get_stats, ai_array, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, version, ai_string, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, destroy, ai_destroy, ZEND_ACC_PUBLIC)
    PHP_ME(HAT_trie, payload_to_bytes, ai_p2b, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
    PHP_FE_END
};

PHP_MINIT_FUNCTION(hat_trie)
{
    zend_class_entry ce;
    INIT_CLASS_ENTRY(ce, "HAT_trie", methods);
    hat_ce = zend_register_internal_class(&ce);
    hat_ce->create_object = hat_create;
    hat_ce->ce_flags |= ZEND_ACC_FINAL | ZEND_ACC_NO_DYNAMIC_PROPERTIES | ZEND_ACC_NOT_SERIALIZABLE;
    memcpy(&hat_handlers, zend_get_std_object_handlers(), sizeof hat_handlers);
    hat_handlers.offset = XtOffsetOf(hat_obj, std);
    hat_handlers.free_obj = hat_free_obj;
    hat_handlers.clone_obj = NULL;
    zend_declare_class_constant_long(hat_ce, "MAX_KEY_LEN", sizeof("MAX_KEY_LEN") - 1, HAT_MAX_KEY_LEN);
    return SUCCESS;
}

PHP_MINFO_FUNCTION(hat_trie)
{
    php_info_print_table_start();
    php_info_print_table_row(2, "HAT-trie NG support", "enabled");
    php_info_print_table_end();
}

zend_module_entry hat_trie_module_entry = {
    STANDARD_MODULE_HEADER, "hat_trie", NULL, PHP_MINIT(hat_trie), NULL, NULL, NULL, PHP_MINFO(hat_trie), "0.1.0", STANDARD_MODULE_PROPERTIES
};

#ifdef COMPILE_DL_HAT_TRIE
ZEND_GET_MODULE(hat_trie)
#endif
