//
// Created by stefan on 3/20/26.
//

#include "memory.h"
#include "object.h"
#include "value.h"

#include <stdio.h>

void initValueArray(ValueArray* array) {
    array->size = 0;
    array->capacity = 0;
    array->values = nullptr;
}

void writeValueArray(ValueArray* array, Value value) {
    if (array->capacity == array->size) {
        auto oldCapacity = array->capacity;
        array->capacity = GROW_CAPACITY(oldCapacity);
        array->values = GROW_ARRAY(Value, array->values, oldCapacity, array->capacity);
    }

    array->values[array->size] = value;
    ++array->size;
}

void freeValueArray(ValueArray* array) {
    FREE_ARRAY(Value, array->values, array->capacity);
    initValueArray(array);
}

void printValue(Value value) {
    switch (value.type) {
        case VAL_BOOL: {
            printf(AS_BOOL(value) ? "true" : "false");
            break;
        }
        case VAL_NIL: {
            printf("nil");
            break;
        }
        case VAL_NUMBER: {
            printf("%g", AS_NUMBER(value));
            break;
        }
        case VAL_OBJ: {
            printObject(value);
            break;
        }
        default: break;
    }
}

bool valuesEqual(Value fst, Value snd) {
    if (fst.type != snd.type) return false;
    switch (fst.type) {
        case VAL_BOOL: return AS_BOOL(fst) == AS_BOOL(snd);
        case VAL_NIL: return true;
        case VAL_NUMBER: return AS_NUMBER(fst) == AS_NUMBER(snd);
        case VAL_OBJ: return objectsEqual(fst, snd);
        default: return false;
    }
}