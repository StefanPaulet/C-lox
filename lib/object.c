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

static ObjString* allocateString(char* heapChars, int length) {
    ObjString* string = ALLOCATE_OBJ(ObjString, OBJ_STRING);
    string->length = length;
    string->chars = heapChars;
    return string;
}

ObjString* copyString(char const* chars, int length) {
    char* heapChars = ALLOCATE(char, length + 1);
    memcpy(heapChars, chars, length);
    heapChars[length] = '\0';
    return allocateString(heapChars, length);
}

ObjString* takeString(char* chars, int length) {
    return allocateString(chars, length);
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
    ObjString* fstString = AS_STRING(fst);
    ObjString* sndString = AS_STRING(snd);
    return fstString->length == sndString->length &&
        memcmp(fstString->chars, sndString->chars, fstString->length) == 0;
}