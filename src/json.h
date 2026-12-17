// A small JSON reader for what Canvas sends back. Parses into a tree of nodes
// held in one block; free it with json_free.
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { J_NULL, J_FALSE, J_TRUE, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct JNode JNode;
struct JNode {
    int type;
    const char *key;        // when inside an object
    const char *str;        // J_STR (unescaped, UTF-8)
    double num; int64_t inum;
    JNode *child, *next;    // first child; next sibling
};

JNode *json_parse(const char *text);    // null if it is not JSON
void json_free(JNode *root);
JNode *json_get(const JNode *obj, const char *key);
JNode *json_at(const JNode *arr, int i);
int json_len(const JNode *arr);
const char *json_str(const JNode *obj, const char *key);     // null if missing or not a string
int64_t json_int(const JNode *obj, const char *key, int64_t fallback);
bool json_is_null(const JNode *obj, const char *key);         // missing counts as null
// "2026-12-18T05:59:00Z" -> unix seconds; 0 if not that shape.
int64_t iso8601(const char *s);
