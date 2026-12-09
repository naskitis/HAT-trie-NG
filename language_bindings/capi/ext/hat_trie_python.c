/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    hat_trie_python.c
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
 * CPython extension: the HAT_trie class implemented directly over the hat_* C API (no ctypes, no Python-level
 * wrapper). str, bytes and bytes-like keys are passed zero-copy (pointer + length).
 * The C sources are compiled into the extension, so it needs no separate libhat_trie.so.
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <string.h>
#include "hat_trie_capi.h"

typedef struct { PyObject_HEAD hat_trie *t; } Obj;

static PyObject *compat_payload_word;   /* hat_trie._compat.payload_word, for exotic payload types (ctypes pointers) */

static const char *STAT_NAMES[] = {"trie_size", "trie_pack_capacity", "hash_slots", "bucket_size_lim", "num_buckets",
    "num_tries", "max_trie_depth"};

static int live(Obj *s) { if (!s->t) { PyErr_SetString(PyExc_ValueError, "HAT_trie is destroyed"); return 0; } return 1; }

static int fail_rc(int rc)
{
    if (rc == HAT_ENOMEM) PyErr_NoMemory();
    else if (rc == HAT_ETOOLONG) PyErr_Format(PyExc_ValueError, "HAT_trie: key longer than %u bytes", HAT_MAX_KEY_LEN);
    else PyErr_SetString(PyExc_ValueError, "HAT_trie: invalid argument");
    return -1;
}

/* A key: str / bytes are used in place; any other bytes-like object is used in place too, through its buffer
 * (held until put_key). The trie takes (pointer, length), so nothing is copied or terminated. */
typedef struct { const uint8_t *p; Py_ssize_t n; Py_buffer view; int has_view; } Key;

static int get_key(PyObject *o, Key *k)
{
    k->has_view = 0;
    if (PyUnicode_Check(o)) { k->p = (const uint8_t *)PyUnicode_AsUTF8AndSize(o, &k->n); return k->p ? 0 : -1; }
    if (PyBytes_Check(o)) { k->p = (const uint8_t *)PyBytes_AS_STRING(o); k->n = PyBytes_GET_SIZE(o); return 0; }
    if (PyObject_GetBuffer(o, &k->view, PyBUF_SIMPLE) < 0) { PyErr_SetString(PyExc_TypeError, "key must be str, bytes or a bytes-like object"); return -1; }
    k->has_view = 1;
    k->p = (const uint8_t *)k->view.buf; k->n = k->view.len;
    return 0;
}
static void put_key(Key *k) { if (k->has_view) PyBuffer_Release(&k->view); }

/* An 8-byte payload word: int (0..2**64-1), None (NULL), str/bytes of <= 8 bytes (zero-padded, native order),
 * or anything hat_trie._compat.payload_word understands (ctypes pointers, arrays). */
static int get_payload(PyObject *o, uint64_t *out)
{
    const char *s = NULL; Py_ssize_t n = 0;
    if (!o || o == Py_None) { *out = 0; return 0; }
    if (PyLong_Check(o)) {
        unsigned long long v = PyLong_AsUnsignedLongLong(o);
        if (v == (unsigned long long)-1 && PyErr_Occurred()) {
            PyErr_Clear();
            PyErr_SetString(PyExc_ValueError, "payload must fit in an unsigned 64-bit integer");
            return -1;
        }
        *out = v; return 0;
    }
    if (PyUnicode_Check(o)) { s = PyUnicode_AsUTF8AndSize(o, &n); if (!s) return -1; }
    else if (PyBytes_Check(o)) { s = PyBytes_AS_STRING(o); n = PyBytes_GET_SIZE(o); }
    else if (PyByteArray_Check(o)) { s = PyByteArray_AS_STRING(o); n = PyByteArray_GET_SIZE(o); }
    if (s) {
        if (n > 8) { PyErr_SetString(PyExc_ValueError, "an 8-byte string payload may be at most 8 bytes"); return -1; }
        uint64_t w = 0; memcpy(&w, s, (size_t)n); *out = w; return 0;
    }
    if (compat_payload_word) {
        PyObject *r = PyObject_CallOneArg(compat_payload_word, o);
        if (!r) return -1;
        unsigned long long v = PyLong_AsUnsignedLongLong(r);
        Py_DECREF(r);
        if (v == (unsigned long long)-1 && PyErr_Occurred()) return -1;
        *out = v; return 0;
    }
    PyErr_SetString(PyExc_TypeError, "payload must be int, None, bytes/str (<= 8 bytes) or a ctypes pointer");
    return -1;
}

static int init_obj(PyObject *self, PyObject *args, PyObject *kw)
{
    static char *kwlist[] = {"hash_slots", "bucket_size_lim", NULL};
    unsigned int hs = 0, bl = 0;
    Obj *s = (Obj *)self;
    if (!PyArg_ParseTupleAndKeywords(args, kw, "|II", kwlist, &hs, &bl)) return -1;
    if (s->t) { hat_free(s->t); s->t = NULL; }
    s->t = hat_new(hs, bl);
    if (!s->t) { PyErr_SetString(PyExc_ValueError, "HAT_trie_init failed: hash_slots / bucket_size_lim out of range"); return -1; }
    return 0;
}

static void dealloc(PyObject *self)
{
    PyTypeObject *tp = Py_TYPE(self);
    Obj *s = (Obj *)self;
    if (s->t) hat_free(s->t);
    tp->tp_free(self);
    Py_DECREF(tp);
}

/* ---- the four dictionary operations -------------------------------------------------------------------------- */
static PyObject *write_op(Obj *s, PyObject *const *a, Py_ssize_t n, int update)
{
    Key k; uint64_t p = 0; int rc;
    if (n < 1 + (update ? 1 : 0) || n > 2) { PyErr_SetString(PyExc_TypeError, update ? "update(key, payload)" : "insert(key, payload=0)"); return NULL; }
    if (!live(s) || get_key(a[0], &k) < 0) return NULL;
    if (n == 2 && get_payload(a[1], &p) < 0) { put_key(&k); return NULL; }
    rc = update ? hat_update(s->t, k.p, (size_t)k.n, p) : hat_insert(s->t, k.p, (size_t)k.n, p);
    put_key(&k);
    if (rc < 0) { fail_rc(rc); return NULL; }
    return PyBool_FromLong(rc);
}
static PyObject *m_insert(PyObject *self, PyObject *const *a, Py_ssize_t n) { return write_op((Obj *)self, a, n, 0); }
static PyObject *m_update(PyObject *self, PyObject *const *a, Py_ssize_t n) { return write_op((Obj *)self, a, n, 1); }

static PyObject *m_remove(PyObject *self, PyObject *key)
{
    Key k; int rc;
    if (!live((Obj *)self) || get_key(key, &k) < 0) return NULL;
    rc = hat_remove(((Obj *)self)->t, k.p, (size_t)k.n);
    put_key(&k);
    if (rc < 0) { fail_rc(rc); return NULL; }
    return PyBool_FromLong(rc);
}

/* returns 1 found (payload in *out), 0 absent, -1 error */
static int lookup(Obj *s, PyObject *key, uint64_t *out)
{
    Key k; int rc;
    if (!live(s) || get_key(key, &k) < 0) return -1;
    rc = hat_search(s->t, k.p, (size_t)k.n, out);
    put_key(&k);
    return rc < 0 ? fail_rc(rc) : rc;
}

static PyObject *m_search(PyObject *self, PyObject *key)
{
    uint64_t v; int rc = lookup((Obj *)self, key, &v);
    if (rc < 0) return NULL;
    if (!rc) Py_RETURN_NONE;
    return PyLong_FromUnsignedLongLong(v);
}

static PyObject *m_get_stats(PyObject *self, PyObject *unused)
{
    hat_stats st; PyObject *d; const uint64_t *v = (const uint64_t *)&st; size_t i;
    (void)unused;
    if (!live((Obj *)self)) return NULL;
    if (hat_get_stats(((Obj *)self)->t, &st) < 0) { fail_rc(HAT_EINVAL); return NULL; }
    if (!(d = PyDict_New())) return NULL;
    for (i = 0; i < sizeof STAT_NAMES / sizeof *STAT_NAMES; i++) {
        PyObject *x = PyLong_FromUnsignedLongLong(v[i]);
        if (!x || PyDict_SetItemString(d, STAT_NAMES[i], x) < 0) { Py_XDECREF(x); Py_DECREF(d); return NULL; }
        Py_DECREF(x);
    }
    PyObject *a = PyUnicode_DecodeUTF8(st.allocator, (Py_ssize_t)strlen(st.allocator), "replace");
    PyObject *b = PyUnicode_DecodeUTF8(st.SIMD_details, (Py_ssize_t)strlen(st.SIMD_details), "replace");
    if (!a || !b || PyDict_SetItemString(d, "allocator", a) < 0 || PyDict_SetItemString(d, "SIMD_details", b) < 0) { Py_XDECREF(a); Py_XDECREF(b); Py_DECREF(d); return NULL; }
    Py_DECREF(a); Py_DECREF(b);
    return d;
}

static PyObject *m_get_version(PyObject *self, PyObject *unused)
{
    char buf[4096];
    (void)unused;
    if (!live((Obj *)self)) return NULL;
    hat_version(((Obj *)self)->t, buf, sizeof buf);
    return PyUnicode_DecodeUTF8(buf, (Py_ssize_t)strlen(buf), "replace");
}

static PyObject *m_destroy(PyObject *self, PyObject *unused)
{
    Obj *s = (Obj *)self; unsigned long long depth;
    (void)unused;
    if (!s->t) Py_RETURN_NONE;
    depth = hat_free(s->t);
    s->t = NULL;
    return PyLong_FromUnsignedLongLong(depth);
}

static PyObject *m_enter(PyObject *self, PyObject *unused) { (void)unused; Py_INCREF(self); return self; }
static PyObject *m_exit(PyObject *self, PyObject *const *a, Py_ssize_t n)
{
    PyObject *r = m_destroy(self, NULL);
    (void)a; (void)n;
    Py_XDECREF(r);
    Py_RETURN_NONE;
}

/* ---- dict-style sugar ---------------------------------------------------------------------------------------- */
static int sq_contains(PyObject *self, PyObject *key) { uint64_t v; return lookup((Obj *)self, key, &v); }

static PyObject *mp_subscript(PyObject *self, PyObject *key)
{
    uint64_t v; int rc = lookup((Obj *)self, key, &v);
    if (rc < 0) return NULL;
    if (!rc) { PyErr_SetObject(PyExc_KeyError, key); return NULL; }
    return PyLong_FromUnsignedLongLong(v);
}

static int mp_ass_subscript(PyObject *self, PyObject *key, PyObject *value)
{
    Obj *s = (Obj *)self; Key k; uint64_t p = 0; int rc;
    if (!live(s) || get_key(key, &k) < 0) return -1;
    if (!value) {
        rc = hat_remove(s->t, k.p, (size_t)k.n); put_key(&k);
        if (rc < 0) return fail_rc(rc);
        if (!rc) { PyErr_SetObject(PyExc_KeyError, key); return -1; }
        return 0;
    }
    if (get_payload(value, &p) < 0) { put_key(&k); return -1; }
    rc = hat_insert(s->t, k.p, (size_t)k.n, p);
    if (rc == 0) rc = hat_update(s->t, k.p, (size_t)k.n, p);
    put_key(&k);
    return rc < 0 ? fail_rc(rc) : 0;
}

static PyMethodDef methods[] = {
    {"insert", (PyCFunction)(void (*)(void))m_insert, METH_FASTCALL, "insert(key, payload=0) -> bool: True if the key was new (an existing key keeps its payload)."},
    {"update", (PyCFunction)(void (*)(void))m_update, METH_FASTCALL, "update(key, payload) -> bool: True if the key existed."},
    {"remove", m_remove, METH_O, "remove(key) -> bool: True if the key existed."},
    {"search", m_search, METH_O, "search(key) -> int | None: the stored 64-bit payload word."},
    {"get_stats", m_get_stats, METH_NOARGS, "get_stats() -> dict of the stat_report fields."},
    {"version", m_get_version, METH_NOARGS, "version() -> str: the library's version string."},
    {"destroy", m_destroy, METH_NOARGS, "destroy() -> max trie depth (None if already destroyed)."},
    {"__enter__", m_enter, METH_NOARGS, NULL},
    {"__exit__", (PyCFunction)(void (*)(void))m_exit, METH_FASTCALL, NULL},
    {NULL, NULL, 0, NULL}
};

static PyType_Slot slots[] = {
    {Py_tp_doc, (void *)"HAT_trie(hash_slots=0, bucket_size_lim=0): dictionary of str/bytes keys to 8-byte payload words."},
    {Py_tp_new, (void *)PyType_GenericNew},
    {Py_tp_init, (void *)init_obj},
    {Py_tp_dealloc, (void *)dealloc},
    {Py_tp_methods, methods},
    {Py_sq_contains, (void *)sq_contains},
    {Py_mp_subscript, (void *)mp_subscript},
    {Py_mp_ass_subscript, (void *)mp_ass_subscript},
    {0, NULL}
};

static PyType_Spec spec = {"hat_trie._ext.HAT_trie", sizeof(Obj), 0, Py_TPFLAGS_DEFAULT | Py_TPFLAGS_BASETYPE, slots};

static int exec_module(PyObject *m)
{
    PyObject *type = PyType_FromSpec(&spec), *compat;
    if (!type) return -1;
    if (PyModule_AddObject(m, "HAT_trie", type) < 0) { Py_DECREF(type); return -1; }
    compat = PyImport_ImportModule("hat_trie._compat");
    if (compat) { compat_payload_word = PyObject_GetAttrString(compat, "payload_word"); Py_DECREF(compat); }
    else PyErr_Clear();            /* standalone import: ctypes-style payloads are then unsupported */
    return PyModule_AddIntConstant(m, "MAX_KEY_LEN", HAT_MAX_KEY_LEN);
}

static PyModuleDef_Slot module_slots[] = {{Py_mod_exec, (void *)exec_module}, {0, NULL}};
static struct PyModuleDef moddef = {PyModuleDef_HEAD_INIT, "hat_trie._ext", "HAT-trie NG native extension", 0, NULL, module_slots, NULL, NULL, NULL};

PyMODINIT_FUNC PyInit__ext(void) { return PyModuleDef_Init(&moddef); }
