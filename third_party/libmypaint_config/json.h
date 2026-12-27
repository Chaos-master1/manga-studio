#pragma once
/* Minimal zero-dependency json-c compatibility stub for pure-C libmypaint under MSVC.
 * Actual .myb JSON brush preset loading is performed via Qt QJsonDocument in MyPaintBrushEngine.cpp. */
#ifndef LIBMYPAINT_STUB_JSON_H
#define LIBMYPAINT_STUB_JSON_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct json_object { int dummy; } json_object;
typedef int json_bool;
typedef int json_type;
#define json_type_object 1
#define json_type_array  2
#define JSON_C_MINOR_VERSION 15

static __inline json_object *json_object_new_object(void) { return 0; }
static __inline int json_object_put(json_object *obj) { (void)obj; return 0; }
static __inline json_object *json_tokener_parse(const char *s) { (void)s; return 0; }
static __inline int json_object_is_type(const json_object *obj, json_type t) { (void)obj; (void)t; return 0; }
static __inline json_bool json_object_object_get_ex(const json_object *obj, const char *key, json_object **val) {
    (void)obj; (void)key; if (val) *val = 0; return 0;
}
static __inline double json_object_get_double(const json_object *obj) { (void)obj; return 0.0; }
static __inline int json_object_get_int(const json_object *obj) { (void)obj; return 0; }
static __inline int json_object_array_length(const json_object *obj) { (void)obj; return 0; }
static __inline json_object *json_object_array_get_idx(const json_object *obj, int idx) { (void)obj; (void)idx; return 0; }

#define json_object_object_foreach(obj, key, val) \
    const char *key = 0; json_object *val = 0; \
    for (int _mp_j_once = 0; _mp_j_once < 0 && (obj) != 0; ++_mp_j_once)

#ifdef __cplusplus
}
#endif

#endif /* LIBMYPAINT_STUB_JSON_H */
