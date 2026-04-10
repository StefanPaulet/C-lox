//
// Created by stefan on 4/6/26.
//

#include "memory.h"
#include "object.h"
#include "value.h"
#include "vm.h"
#include <stdio.h>
#include <string.h>

static Obj* allocateObject(int size, ObjType type) {
    Obj* object = (Obj*) reallocate(nullptr, 0, size);
    object->type = type;
    object->next = vm.objects;
    vm.objects = object;
    return object;
}

static ObjString* allocateString(int length) {
    ObjString* string = (ObjString*)allocateObject((int)(sizeof(ObjString) + length + 1), OBJ_STRING);
    string->length = length;
    string->hash = 0;
    return string;
}

ObjString* copyString(char const* chars, int length) {
    uint32_t hash = hashString(chars, length);
    ObjString* interned = tableFindString(&vm.strings, chars, length, hash);
    if (interned != nullptr) {
        return interned;
    }

    ObjString* string = allocateString(length);
    memcpy(string->chars, chars, length);
    string->chars[length] = '\0';
    string->hash = hash;
    tableSet(&vm.strings, OBJ_VAL(string), NIL_VAL);

    return string;
}

ObjString* concatenateStrings(ObjString const* lhs, ObjString const* rhs) {
    int length = lhs->length + rhs->length;

    ObjString* result = allocateString(length);
    memcpy(result->chars, lhs->chars, lhs->length);
    memcpy(result->chars + lhs->length, rhs->chars, rhs->length);
    result->chars[length] = '\0';

    uint32_t hash = hashString(result->chars, length);
    result->hash = hash;

    ObjString* interned = tableFindString(&vm.strings, result->chars, length, hash);
    if (interned != nullptr) {
        vm.objects = vm.objects->next;
        reallocate(result, sizeof(ObjString) + result->length + 1, 0);
        return interned;
    }
    tableSet(&vm.strings, OBJ_VAL(result), NIL_VAL);
    return result;
}

uint32_t hashString(char const* key, int length) {
    uint32_t hash = 2166136261u;
    for (int i = 0; i < length; ++i) {
        hash ^= (uint8_t)key[i];
        hash *= 16777619;
    }
    return hash;
}

void printObject(Value value) {
    switch (OBJ_TYPE(value)) {
        case OBJ_STRING: {
            printf("%s", AS_CSTRING(value));
            break;
        }
    }
}

bool objectsEqual(Value fst, Value snd) {
    //TODO: change this when adding more objects
    return AS_STRING(fst) == AS_STRING(snd);
}

uint32_t hashObject(Value obj) {
    //TODO: change this when adding more objects
    return AS_STRING(obj)->hash;
}