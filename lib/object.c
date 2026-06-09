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
    object->isMarked = false;
    vm.objects = object;

#ifdef DEBUG_LOG_GC
    printf("%p allocate %d for %d\n", (void*)object, size, type);
#endif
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
    function->upvalueCount = 0;
    function->name = nullptr;
    initChunk(&function->chunk);
    return function;
}

ObjClosure* newClosure(ObjFunction* function) {
    ObjUpvalue** upvalues = ALLOCATE(ObjUpvalue*, function->upvalueCount);
    for (int idx = 0; idx < function->upvalueCount; ++idx) {
        upvalues[idx] = nullptr;
    }

    ObjClosure* closure = (ObjClosure*) allocateObject(sizeof(ObjClosure), OBJ_CLOSURE);
    closure->function = function;
    closure->upvalues = upvalues;
    closure->upvalueCount = function->upvalueCount;
    return closure;
}

ObjUpvalue* newUpvalue(Value* slot) {
    ObjUpvalue* upvalue = (ObjUpvalue*) allocateObject(sizeof(ObjUpvalue), OBJ_UPVALUE);
    upvalue->location = slot;
    upvalue->closed = NIL_VAL;
    upvalue->next = nullptr;
    return upvalue;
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

    push(OBJ_VAL(string));
    tableSet(&vm.strings, string, NIL_VAL);
    pop();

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

    push(OBJ_VAL(result));
    tableSet(&vm.strings, result, NIL_VAL);
    pop();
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

ObjClass* newClass(ObjString* name) {
    ObjClass* class = ALLOCATE_OBJ(ObjClass, OBJ_CLASS);
    class->name = name;
    initTable(&class->methods);
    return class;
}

ObjInstance* newInstance(ObjClass* class) {
    ObjInstance* instance = ALLOCATE_OBJ(ObjInstance, OBJ_INSTANCE);
    instance->class = class;
    initTable(&instance->fields);
    return instance;
}

ObjBoundMethod* newBoundMethod(Value receiver, ObjClosure* method) {
    ObjBoundMethod* boundMethod = ALLOCATE_OBJ(ObjBoundMethod, OBJ_BOUND_METHOD);
    boundMethod->receiver = receiver;
    boundMethod->method = method;
    return boundMethod;
}

void printObject(Value value) {
    switch (OBJ_TYPE(value)) {
        case OBJ_BOUND_METHOD: {
            printFunction(AS_BOUND_METHOD(value)->method->function);
            break;
        }
        case OBJ_CLASS: {
            printf("class %s", AS_CLASS(value)->name->chars);
            break;
        }
        case OBJ_CLOSURE: {
            printFunction(AS_CLOSURE(value)->function);
            break;
        }
        case OBJ_FUNCTION: {
            printFunction(AS_FUNCTION(value));
            break;
        }
        case OBJ_INSTANCE: {
            printf("%s instance", AS_INSTANCE(value)->class->name->chars);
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
        case OBJ_UPVALUE: {
            printf("upvalue");
            break;
        }
    }
}

bool objectsEqual(Value fst, Value snd) {
    //TODO: change this when adding more objects
    return AS_STRING(fst) == AS_STRING(snd);
}