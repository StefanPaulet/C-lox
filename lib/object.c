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

static void printFunction(ObjFunction const* function) {
    if (function->name == nullptr) {
        printf("<script>");
        return;
    }
    printf("<fn %s>", function->name->chars);
}

ObjFunction* newFunction() {
    ObjFunction* function = (ObjFunction*)allocateObject(sizeof(ObjFunction), OBJ_FUNCTION);
    function->arity = 0;
    function->name = nullptr;
    initChunk(&function->chunk);
    return function;
}

ObjNative* newNative(int expArgCount, NativeFn function) {
    ObjNative* native = (ObjNative*)allocateObject(sizeof(ObjNative), OBJ_NATIVE);
    native->expArgCount = expArgCount;
    native->function = function;
    return native;
}

ObjString* copyString(char const* chars, int length) {
    ObjString* string = allocateString(length);
    memcpy(string->chars, chars, length);
    string->chars[length] = '\0';

    uint32_t hash = hashString(string->chars, length);
    ObjString* interned = tableFindString(&vm.strings, string->chars, length, hash);
    if (interned != nullptr) {
        vm.objects = vm.objects->next;
        reallocate(string, (sizeof(ObjString) + length + 1), 0);
        return interned;
    }

    string->hash = hash;
    tableSet(&vm.strings, string, NIL_VAL);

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
    tableSet(&vm.strings, result, NIL_VAL);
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
        case OBJ_FUNCTION: {
            printFunction(AS_FUNCTION(value));
            break;
        }
        case OBJ_NATIVE: {
            printf("<native fn>");
            break;
        }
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