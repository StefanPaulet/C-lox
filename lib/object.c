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

ObjString* makeString(int length) {
    ObjString* string = (ObjString*)allocateObject(sizeof(ObjString) - sizeof(char*) + length + 1, OBJ_STRING);
    string->length = length;
    string->ownsChars = true;
    return string;
}

ObjString* makeConstString(char const* chars, int length) {
    ObjString* string = (ObjString*)allocateObject(sizeof(ObjString), OBJ_STRING);
    string->length = length;
    string->ownsChars = false;
    string->data.chars = chars;
    return string;
}

void printObject(Value value) {
    switch (OBJ_TYPE(value)) {
        case OBJ_STRING: {
            printf("%.*s", AS_STRING(value)->length, AS_CSTRING(value));
            break;
        }
    }
}

bool objectsEqual(Value fst, Value snd) {
    //TODO: change this when adding more objects
    ObjString const* fstString = AS_STRING(fst);
    ObjString const* sndString = AS_STRING(snd);
    char const* fstData = AS_CSTRING(fst);
    char const* sndData = AS_CSTRING(snd);
    return fstString->length == sndString->length &&
        memcmp(fstData, sndData, fstString->length) == 0;
}