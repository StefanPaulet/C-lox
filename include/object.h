//
// Created by stefan on 4/6/26.
//

#ifndef CLOX_OBJECT_H
#define CLOX_OBJECT_H

#include "common.h"
#include "value.h"

#define OBJ_TYPE(value) (AS_OBJ(value)->type)

#define IS_STRING(value) isObjType(value, OBJ_STRING)

#define AS_STRING(value) ((ObjString*)AS_OBJ(value))
#define AS_CSTRING(value) (((ObjString*)AS_OBJ(value))->chars)

typedef enum {
    OBJ_STRING,
} ObjType;

struct Obj {
    ObjType type;
    struct Obj* next;
};

static inline bool isObjType(Value value, ObjType type) {
    return IS_OBJ(value) && AS_OBJ(value)->type == type;
}

struct ObjString {
    Obj obj;
    int length;
    uint32_t hash;
    char chars[];
};

ObjString* copyString(char const* chars, int length);
uint32_t hashString(char const* key, int length);
ObjString* concatenateStrings(ObjString const* lhs, ObjString const* rhs);

void printObject(Value value);
bool objectsEqual(Value fst, Value snd);
uint32_t hashObject(Value obj);

#endif //CLOX_OBJECT_H
