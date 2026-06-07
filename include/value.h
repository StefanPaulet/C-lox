//
// Created by stefan on 3/20/26.
//

#ifndef CLOX_VALUE_H
#define CLOX_VALUE_H

#include "common.h"

typedef struct ObjString ObjString;

typedef enum {
    VAL_BOOL,
    VAL_NIL,
    VAL_NUMBER,
    VAL_OBJ,
    VAL_EMPTY
} ValueType;

typedef struct Obj Obj;

typedef struct {
    ValueType type;
    union {
        bool boolean;
        double number;
        Obj* obj;
    } as;
} Value;

#define BOOL_VAL(value) ((Value) { VAL_BOOL, {.boolean = value }})
#define NIL_VAL ((Value) { VAL_NIL, {.number = 0 }})
#define NUMBER_VAL(value) ((Value) { VAL_NUMBER, {.number = value }})
#define OBJ_VAL(value) ((Value) { VAL_OBJ, {.obj = (Obj*)value }})
#define EMPTY_VAL(value) ((Value) { VAL_EMPTY, {.boolean = value }})

#define AS_BOOL(value) ((value).as.boolean)
#define AS_NUMBER(value) ((value).as.number)
#define AS_OBJ(value) ((value).as.obj)

#define IS_BOOL(value) ((value).type == VAL_BOOL)
#define IS_NIL(value) ((value).type == VAL_NIL)
#define IS_NUMBER(value) ((value).type == VAL_NUMBER)
#define IS_OBJ(value) ((value).type == VAL_OBJ)
#define IS_EMPTY(value) ((value).type == VAL_EMPTY)

typedef struct {
    int size;
    int capacity;
    Value* values;
} ValueArray;

void initValueArray(ValueArray* array);
void writeValueArray(ValueArray* array, Value value);
void freeValueArray(ValueArray* array);
void printValue(Value value);
bool valuesEqual(Value fst, Value snd);

#endif //CLOX_VALUE_H
