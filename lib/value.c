//
// Created by stefan on 3/20/26.
//

#include "value.h"
#include "memory.h"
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
    printf("%g", value);
}