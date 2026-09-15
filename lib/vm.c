//
// Created by stefan on 3/26/26.
//

#include "compiler.h"
#include "debug.h"
#include "memory.h"
#include "object.h"
#include "vm.h"

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

VM vm;

static void resetStack() {
    vm.stackTop = vm.stack;
    vm.frameCount = 0;
    vm.openUpvalues = nullptr;
}

static bool isFalsey(Value value) {
    return IS_NIL(value) || (IS_BOOL(value) && !AS_BOOL(value));
}
static Value peek(int distance) {
    return vm.stackTop[-1 - distance];
}

static void runtimeError(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputs("\n", stderr);

    for (int i = vm.frameCount - 1; i >= 0; i--) {
        CallFrame const* currFrame = &vm.frames[i];
        ObjFunction const* function = currFrame->closure->function;
        int instruction = (int)(currFrame->ip - function->chunk.code - 1);
        fprintf(stderr, "[line %d] in ", getLine(&function->chunk, instruction));
        if (function->name == NULL) {
            fprintf(stderr, "script\n");
        } else {
            fprintf(stderr, "%s()\n", function->name->chars);
        }
    }

    resetStack();
}

static void defineNative(char const* name, int expArgCount, NativeFn function) {
    push(OBJ_VAL(copyString(name, (int)strlen(name))));
    push(OBJ_VAL(newNative(expArgCount, function)));
    writeValueArray(&vm.globalVals, vm.stack[1]);
    writeValueArray(&vm.globalVarNames, vm.stack[0]);
    tableSet(&vm.globalNames, AS_STRING(vm.stack[0]), NUMBER_VAL(vm.globalVals.size - 1));
    pop();
    pop();
}
static Value clockNative([[maybe_unused]] int argCount, [[maybe_unused]] Value* args) {
    return NUMBER_VAL((double) clock() / CLOCKS_PER_SEC);
}
static Value classHasFieldNative(int argCount, Value* args) {
    if (argCount != 2) return BOOL_VAL(false);
    if (!IS_INSTANCE(args[0])) return BOOL_VAL(false);
    if (!IS_STRING(args[1])) return BOOL_VAL(false);
    ObjInstance* instance = AS_INSTANCE(args[0]);
    ObjString const* field = AS_STRING(args[1]);

    Value dummy;
    return BOOL_VAL(tableGet(&instance->fields, field, &dummy));
}

static InterpretResult unaryMinus() {
    Value val = pop();
    if (!IS_NUMBER(val)) {
        runtimeError("Operand must be a number.");
        return INTERPRET_RUNTIME_ERROR;
    }
    push(NUMBER_VAL(-AS_NUMBER(val)));
    return INTERPRET_OK;
}

static InterpretResult add() {
    Value rhs = pop();
    Value lhs = pop();
    if (IS_STRING(lhs) && IS_STRING(rhs)) {
        push(lhs);
        push(rhs);
        ObjString* result = concatenateStrings(AS_STRING(lhs), AS_STRING(rhs));
        pop();
        pop();
        push(OBJ_VAL(result));
        return INTERPRET_OK;
    }
    if (IS_NUMBER(lhs) && IS_NUMBER(rhs)) {
        push(NUMBER_VAL(AS_NUMBER(lhs) + AS_NUMBER(rhs)));
        return INTERPRET_OK;
    }
    runtimeError("Operands must be two numbers or two strings.");
    return INTERPRET_RUNTIME_ERROR;
}

static bool call(ObjClosure* closure, int argCount) {
    if (argCount != closure->function->arity) {
        runtimeError("Expected %d arguments but got %d.", closure->function->arity, argCount);
        return false;
    }

    if (vm.frameCount == FRAMES_MAX) {
        runtimeError("Stack overflow.");
        return false;
    }
    CallFrame* frame = &vm.frames[vm.frameCount++];

    frame->closure = closure;
    frame->ip = closure->function->chunk.code;
    frame->slots = vm.stackTop - argCount - 1;
    return true;
}
static bool native(ObjNative* native, int argCount) {
    if (argCount != native->expArgCount) {
        runtimeError("Expected %d arguments, but got %d.", native->expArgCount, argCount);
        return false;
    }
    Value result = native->function(argCount, vm.stackTop - argCount);
    vm.stackTop -= argCount + 1;
    push(result);
    return true;
}
static bool callValue(Value callee, int argCount) {
    if (IS_OBJ(callee)) {
        switch (OBJ_TYPE(callee)) {
            case OBJ_BOUND_METHOD: {
                ObjBoundMethod* bound = AS_BOUND_METHOD(callee);
                vm.stackTop[-argCount - 1] = bound->receiver;
                return call(bound->method, argCount);
            }
            case OBJ_CLOSURE:
                return call(AS_CLOSURE(callee), argCount);
            case OBJ_CLASS: {
                ObjClass *class = AS_CLASS(callee);
                vm.stackTop[-argCount - 1] = OBJ_VAL(newInstance(class));
                Value initializer;
                if (tableGet(&class->methods, vm.initString, &initializer)) {
                    return call(AS_CLOSURE(initializer), argCount);
                } else if (argCount != 0) {
                    runtimeError("Expected 0 arguments but got %d.", argCount);
                    return false;
                }
                return true;
            }
            case OBJ_NATIVE:
                return native(AS_NATIVE(callee), argCount);
            default:
                break;
        }
    }
    runtimeError("Can only call functions and classes.");
    return false;
}

static ObjUpvalue* captureUpvalue(Value* local) {
    ObjUpvalue* prevUpvalue = nullptr;
    ObjUpvalue* upvalue = vm.openUpvalues;
    while (upvalue != nullptr && upvalue->location > local) {
        prevUpvalue = upvalue;
        upvalue = upvalue->next;
    }

    if (upvalue != nullptr && upvalue->location == local) {
        return upvalue;
    }

    ObjUpvalue* createdUpvalue = newUpvalue(local);
    createdUpvalue->next = upvalue;
    if (prevUpvalue == nullptr) {
        vm.openUpvalues = createdUpvalue;
    } else {
        prevUpvalue->next = createdUpvalue;
    }

    return createdUpvalue;
}
static void closeUpvalues(Value const* last) {
    while (vm.openUpvalues != nullptr && vm.openUpvalues->location >= last) {
        ObjUpvalue* upvalue = vm.openUpvalues;
        upvalue->closed = *upvalue->location;
        upvalue->location = &upvalue->closed;
        vm.openUpvalues = upvalue->next;
    }
}

static InterpretResult ternary() {
    Value ifFalse = pop();
    Value ifTrue = pop();
    Value condition = pop();
    if (isFalsey(condition)) {
        push(ifFalse);
    } else {
        push(ifTrue);
    }
    return INTERPRET_OK;
}

static InterpretResult getGlobal(uint32_t globalIdx) {
    Value value = vm.globalVals.values[globalIdx];
    if (IS_EMPTY(value)) {
        Value varName = vm.globalVarNames.values[globalIdx];
        runtimeError("Undefined variable '%s'.", AS_STRING(varName)->chars);
        return INTERPRET_RUNTIME_ERROR;
    }
    push(value);
    return INTERPRET_OK;
}
static void defineGlobal(uint32_t globalIdx) {
    vm.globalVals.values[globalIdx] = pop();
}
static InterpretResult setGlobal(uint32_t globalIdx) {
    Value value = vm.globalVals.values[globalIdx];
    if (IS_EMPTY(value)) {
        Value varName = vm.globalVarNames.values[globalIdx];
        runtimeError("Undefined variable '%s'.", AS_STRING(varName)->chars);
        return INTERPRET_RUNTIME_ERROR;
    }
    vm.globalVals.values[globalIdx] = peek(0);
    return INTERPRET_OK;
}

static InterpretResult bindMethod(ObjClass* class, ObjString* name) {
    Value method;
    if (!tableGet(&class->methods, name, &method)) {
        runtimeError("Undefined property '%s'.", name->chars);
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjBoundMethod* bound = newBoundMethod(peek(0), AS_CLOSURE(method));
    pop();
    push(OBJ_VAL(bound));
    return INTERPRET_OK;
}
static InterpretResult getProperty(ObjString* name) {
    Value top = peek(0);
    if (!IS_INSTANCE(top)) {
        runtimeError("Only instances have properties.");
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjInstance* instance = AS_INSTANCE(top);
    Value value;
    if (tableGet(&instance->fields, name, &value)) {
        pop();
        push(value);
        return INTERPRET_OK;
    }

    return bindMethod(instance->class, name);
}
static InterpretResult setProperty(ObjString* name) {
    Value top = peek(1);
    if (!IS_INSTANCE(top)) {
        runtimeError("Only instances have fields.");
        return INTERPRET_RUNTIME_ERROR;
    }

    ObjInstance* instance = AS_INSTANCE(top);
    tableSet(&instance->fields, name, peek(0));
    Value value = pop();
    pop();
    push(value);
    return INTERPRET_OK;
}

static void defineMethod(ObjString* name) {
    Value method = peek(0);
    ObjClass* class = AS_CLASS(peek(1));
    tableSet(&class->methods, name, method);
    pop();
}
static InterpretResult invokeFromClass(ObjClass* class, ObjString* methodName, int argCount) {
    Value method;
    if (!tableGet(&class->methods, methodName, &method)) {
        runtimeError("Undefined property '%s'.", methodName->chars);
        return INTERPRET_RUNTIME_ERROR;
    }
    return call(AS_CLOSURE(method), argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
}
static InterpretResult invoke(ObjString* name, int argCount) {
    Value receiver = peek(argCount);

    if (!IS_INSTANCE(receiver)) {
        runtimeError("Only instances have methods.");
        return INTERPRET_RUNTIME_ERROR;
    }
    ObjInstance* instance = AS_INSTANCE(receiver);

    Value value;
    if (tableGet(&instance->fields, name, &value)) {
        vm.stackTop[-argCount - 1] = value;
        return callValue(value, argCount) ? INTERPRET_OK : INTERPRET_RUNTIME_ERROR;
    }

    return invokeFromClass(instance->class, name, argCount);
}

static InterpretResult resolveSuper(ObjString* name) {
    ObjClass* superclass = AS_CLASS(pop());

    return bindMethod(superclass, name);
}

static InterpretResult run() {
    CallFrame* frame = &vm.frames[vm.frameCount - 1];
#define READ_BYTE() (*frame->ip++)
#define READ_SHORT() (frame->ip += 2, (uint16_t)((frame->ip[-1] << 8) | frame->ip[-2]))
#define READ_LONG() (frame->ip += 3, (uint16_t)((frame->ip[-1] << 16) | (frame->ip[-2] << 8) | frame->ip[-3]))
#define READ_CONSTANT() (frame->closure->function->chunk.constants.values[READ_BYTE()])
#define READ_LONG_CONSTANT() (frame->closure->function->chunk.constants.values[READ_LONG()])
#define READ_STRING() (AS_STRING(READ_CONSTANT()))
#define READ_LONG_STRING() (AS_STRING(READ_LONG_CONSTANT()))
#define BINARY_OP(valueType, op) \
    do { \
        Value rhs = pop(); \
        Value lhs = pop(); \
        if (!IS_NUMBER(lhs) || !IS_NUMBER(rhs)) { \
            runtimeError("Operands must be numbers."); \
            return INTERPRET_RUNTIME_ERROR; \
        } \
        double lhsNum = AS_NUMBER(lhs); \
        double rhsNum = AS_NUMBER(rhs); \
        push(valueType(lhsNum op rhsNum)); \
    } while(false)
#define RETURN_IF_ERR(expr) \
    do { \
        InterpretResult result = expr; \
        if (result != INTERPRET_OK) { \
            return result;  \
        } \
    } while(false)

    while(true) {
#ifdef DEBUG_TRACE_EXECUTION
        printf("        ");
        for (Value const* slot = vm.stack; slot < vm.stackTop; ++slot) {
            printf("[ ");
            printValue(*slot);
            printf(" ]");
        }
        printf("\n");
        disassembleInstruction(&frame->closure->function->chunk, (int)(frame->ip - frame->closure->function->chunk.code));
#endif
        uint8_t instruction = READ_BYTE();
        switch (instruction) {
            case OP_CONSTANT: {
                Value constant = READ_CONSTANT();
                push(constant);
                break;
            }
            case OP_LONG_CONSTANT: {
                Value constant = READ_LONG_CONSTANT();
                push(constant);
                break;
            }
            case OP_NIL: push(NIL_VAL); break;
            case OP_TRUE: push(BOOL_VAL(true)); break;
            case OP_FALSE: push(BOOL_VAL(false)); break;
            case OP_POP: pop(); break;
            case OP_GET_LOCAL: {
                uint8_t slot = READ_BYTE();
                push(frame->slots[slot]);
                break;
            }
            case OP_GET_LOCAL_LONG: {
                uint32_t slot = READ_LONG();
                push(frame->slots[slot]);
                break;
            }
            case OP_SET_LOCAL: {
                uint8_t slot = READ_BYTE();
                frame->slots[slot] = peek(0);
                break;
            }
            case OP_SET_LOCAL_LONG: {
                uint32_t slot = READ_LONG();
                frame->slots[slot] = peek(0);
                break;
            }
            case OP_GET_UPVALUE: {
                uint8_t slot = READ_BYTE();
                push(*frame->closure->upvalues[slot]->location);
                break;
            }
            case OP_SET_UPVALUE: {
                uint8_t slot = READ_BYTE();
                *frame->closure->upvalues[slot]->location = peek(0);
                break;
            }
            case OP_GET_GLOBAL: {
                uint8_t globalIdx = READ_BYTE();
                RETURN_IF_ERR(getGlobal(globalIdx));
                break;
            }
            case OP_GET_GLOBAL_LONG: {
                uint32_t globalIdx = READ_LONG();
                RETURN_IF_ERR(getGlobal(globalIdx));
                break;
            }
            case OP_SET_GLOBAL: {
                uint8_t globalIdx = READ_BYTE();
                RETURN_IF_ERR(setGlobal(globalIdx));
                break;
            }
            case OP_SET_GLOBAL_LONG: {
                uint32_t globalIdx = READ_LONG();
                RETURN_IF_ERR(setGlobal(globalIdx));
                break;
            }
            case OP_DEFINE_GLOBAL: {
                uint8_t globalIdx = READ_BYTE();
                defineGlobal(globalIdx);
                break;
            }
            case OP_DEFINE_GLOBAL_LONG: {
                uint32_t globalIdx = READ_LONG();
                defineGlobal(globalIdx);
                break;
            }
            case OP_EQUAL: {
                Value rhs = pop();
                Value lhs = pop();
                push BOOL_VAL(valuesEqual(lhs, rhs));
                break;
            }
            case OP_GREATER: BINARY_OP(BOOL_VAL, >); break;
            case OP_LESS: BINARY_OP(BOOL_VAL, <); break;
            case OP_NEGATE: RETURN_IF_ERR(unaryMinus()); break;
            case OP_ADD: add(); break;
            case OP_SUBTRACT: BINARY_OP(NUMBER_VAL, -); break;
            case OP_MULTIPLY: BINARY_OP(NUMBER_VAL, *); break;
            case OP_DIVIDE: BINARY_OP(NUMBER_VAL, /); break;
            case OP_NOT: push(BOOL_VAL(isFalsey(pop()))); break;
            case OP_TERNARY: RETURN_IF_ERR(ternary()); break;
            case OP_PRINT: {
                printValue(pop());
                printf("\n");
                break;
            }
            case OP_DUP: {
                push(peek(0));
                break;
            }
            case OP_JUMP: {
                uint16_t offset = READ_SHORT();
                frame->ip += offset;
                break;
            }
            case OP_JUMP_IF_FALSE: {
                uint16_t offset = READ_SHORT();
                if (isFalsey(peek(0))) frame->ip += offset;
                break;
            }
            case OP_LOOP: {
                uint16_t offset = READ_SHORT();
                frame->ip -= offset;
                break;
            }
            case OP_CALL: {
                int argCount = READ_BYTE();
                if (!callValue(peek(argCount), argCount)) {
                    return INTERPRET_RUNTIME_ERROR;
                }
                frame = &vm.frames[vm.frameCount - 1];
                break;
            }
            case OP_INVOKE:
            case OP_INVOKE_LONG: {
                ObjString* method;
                if (instruction == OP_INVOKE) {
                    method = READ_STRING();
                } else {
                    method = READ_LONG_STRING();
                }
                int argCount = READ_BYTE();
                RETURN_IF_ERR(invoke(method, argCount));
                frame = &vm.frames[vm.frameCount - 1];
                break;
            }
            case OP_SUPER_INVOKE:
            case OP_SUPER_INVOKE_LONG: {
                ObjString* method;
                if (instruction == OP_SUPER_INVOKE) {
                    method = READ_STRING();
                } else {
                    method = READ_LONG_STRING();
                }
                int argCount = READ_BYTE();
                ObjClass* superClass = AS_CLASS(pop());
                RETURN_IF_ERR(invokeFromClass(superClass, method, argCount));
                frame = &vm.frames[vm.frameCount - 1];
                break;
            }
            case OP_CLOSURE: {
                ObjFunction* function = AS_FUNCTION(READ_CONSTANT());
                ObjClosure* closure = newClosure(function);
                push(OBJ_VAL(closure));
                for (int idx = 0; idx < closure->upvalueCount; ++idx) {
                    bool isLocal = READ_BYTE();
                    uint8_t index = READ_BYTE();
                    if (isLocal) {
                        closure->upvalues[idx] = captureUpvalue(frame->slots + index);
                    } else {
                        closure->upvalues[idx] = frame->closure->upvalues[index];
                    }
                }
                break;
            }
            case OP_CLOSURE_LONG: {
                ObjFunction* function = AS_FUNCTION(READ_LONG_CONSTANT());
                ObjClosure* closure = newClosure(function);
                push(OBJ_VAL(closure));
                break;
            }
            case OP_CLOSE_UPVALUE: {
                closeUpvalues(vm.stackTop - 1);
                pop();
                break;
            }
            case OP_RETURN: {
                Value result = pop();
                closeUpvalues(frame->slots);
                --vm.frameCount;
                if (vm.frameCount == 0) {
                    pop();
                    return INTERPRET_OK;
                }

                vm.stackTop = frame->slots;
                push(result);
                frame = &vm.frames[vm.frameCount - 1];
                break;
            }
            case OP_CLASS: {
                push(OBJ_VAL(newClass(READ_STRING())));
                break;
            }
            case OP_CLASS_LONG: {
                push(OBJ_VAL(newClass(READ_LONG_STRING())));
                break;
            }
            case OP_INHERIT: {
                Value superclass = peek(1);
                ObjClass* subclass = AS_CLASS(peek(0));
                if (!IS_CLASS(superclass)) {
                    runtimeError("Superclass must be a class.");
                    return INTERPRET_RUNTIME_ERROR;
                }
                tableAddAll(&AS_CLASS(superclass)->methods, &subclass->methods);
                pop();
                break;
            }
            case OP_GET_SUPER: {
                RETURN_IF_ERR(resolveSuper(READ_STRING()));
                break;
            }
            case OP_GET_SUPER_LONG: {
                RETURN_IF_ERR(resolveSuper(READ_LONG_STRING()));
                break;
            }
            case OP_GET_PROPERTY: {
                RETURN_IF_ERR(getProperty(READ_STRING()));
                break;
            }
            case OP_GET_PROPERTY_LONG: {
                RETURN_IF_ERR(getProperty(READ_LONG_STRING()));
                break;
            }
            case OP_SET_PROPERTY: {
                RETURN_IF_ERR(setProperty(READ_STRING()));
                break;
            }
            case OP_SET_PROPERTY_LONG: {
                RETURN_IF_ERR(setProperty(READ_LONG_STRING()));
                break;
            }
            case OP_METHOD: {
                defineMethod(READ_STRING());
                break;
            }
            case OP_METHOD_LONG: {
                defineMethod(READ_LONG_STRING());
                break;
            }
            default: return INTERPRET_COMPILE_ERROR;
        }
    }
#undef READ_BYTE
#undef READ_SHORT
#undef READ_LONG
#undef READ_CONSTANT
#undef READ_LONG_CONSTANT
#undef READ_STRING
#undef BINARY_OP
#undef RETURN_IF_ERR
}

void initVM() {
    resetStack();
    vm.objects = nullptr;
    initTable(&vm.globalNames);
    initValueArray(&vm.globalVals);
    initTable(&vm.strings);

    vm.grayCount = 0;
    vm.grayCapacity = 0;
    vm.grayStack = nullptr;

    vm.bytesAllocated = 0;
    vm.nextGC = 1024 * 1024;

    vm.initString = nullptr;
    vm.initString = copyString("init", 4);

    defineNative("clock", 0, clockNative);
    defineNative("classHasField", 2, classHasFieldNative);
}

void freeVM() {
    freeTable(&vm.globalNames);
    freeValueArray(&vm.globalVals);
    freeTable(&vm.strings);
    vm.initString = nullptr;
    freeObjects();
    free(vm.grayStack);
}

void push(Value value) {
    *vm.stackTop = value;
    ++vm.stackTop;
}

Value pop() {
    vm.stackTop--;
    return *vm.stackTop;
}

InterpretResult interpret(char const* source) {
    ObjFunction* function = compile(source);
    if (function == nullptr) return INTERPRET_COMPILE_ERROR;

    push(OBJ_VAL(function));
    ObjClosure* closure = newClosure(function);
    pop();
    push(OBJ_VAL(closure));
    call(closure, 0);


    return run();
}