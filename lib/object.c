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

ObjString* allocateString(int length) {
    ObjString* string = (ObjString*)allocateObject((int)(sizeof(ObjString) + length + 1), OBJ_STRING);
    string->length = length;
    return string;
}

ObjString* copyString(char const* chars, int length) {
    ObjString* string = allocateString(length);
    memcpy(string->chars, chars, length);
    string->chars[length] = '\0';
    return string;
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
    ObjString const* fstString = AS_STRING(fst);
    ObjString const* sndString = AS_STRING(snd);
    return fstString->length == sndString->length &&
        memcmp(fstString->chars, sndString->chars, fstString->length) == 0;
}