//
// Created by stefan on 3/20/26.
//

#include "memory.h"
#include "vm.h"
#include <stdlib.h>

static void freeObject(Obj* object) {
    switch (object->type) {
        case OBJ_STRING: {
            ObjString* string = (ObjString*)object;
            if (string->ownsChars) {
                reallocate(string, sizeof(ObjString) - sizeof(char*) + string->length + 1, 0);
            }
            else {
                reallocate(string, sizeof(ObjString), 0);
            }
            break;
        }
    }
}

void* reallocate(void* pointer, size_t oldSize, size_t newSize) {
    if (newSize == 0) {
        free(pointer);
        return nullptr;
    }

    void* result = realloc(pointer, newSize);
    if (result == nullptr) {
        exit(1);
    }
    return result;
}

void freeObjects() {
    Obj* object = vm.objects;
    while (object != nullptr) {
        Obj* next = object->next;
        freeObject(object);
        object = next;
    }
}