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
#include <string.h>
#include <sys/resource.h>

VM vm;

static void resetStack() {
    vm.stackTop = vm.stack;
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

    int instruction = (int)(vm.ip - vm.chunk->code - 1);
    int line = getLine(vm.chunk, instruction);
    fprintf(stderr, "[line %d] in script\n", line);
    resetStack();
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
        ObjString* result = concatenateStrings(AS_STRING(lhs), AS_STRING(rhs));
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
        runtimeError("Undefined variable.");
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
        runtimeError("Undefined variable.");
        return INTERPRET_RUNTIME_ERROR;
    }
    vm.globalVals.values[globalIdx] = peek(0);
    return INTERPRET_OK;
}

static InterpretResult run() {
    resetStack();
#define READ_BYTE() (*vm.ip++)
#define READ_SHORT() (vm.ip += 2, (uint16_t)((vm.ip[-1] << 8) | vm.ip[-2]))
#define READ_LONG() (vm.ip += 3, (uint16_t)((vm.ip[-1] << 16) | (vm.ip[-2] << 8) | vm.ip[-3]))
#define READ_CONSTANT() (vm.chunk->constants.values[READ_BYTE()])
#define READ_LONG_CONSTANT() (vm.chunk->constants.values[READ_BYTE() | (READ_BYTE() << 8) | (READ_BYTE() << 16)])
#define READ_STRING() (AS_STRING(READ_CONSTANT()))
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
        disassembleInstruction(vm.chunk, (int)(vm.ip - vm.chunk->code));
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
                push(vm.stack[slot]);
                break;
            }
            case OP_GET_LOCAL_LONG: {
                uint32_t slot = READ_LONG();
                push(vm.stack[slot]);
                break;
            }
            case OP_SET_LOCAL: {
                uint8_t slot = READ_BYTE();
                vm.stack[slot] = peek(0);
                break;
            }
            case OP_SET_LOCAL_LONG: {
                uint32_t slot = READ_LONG();
                vm.stack[slot] = peek(0);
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
                vm.ip += offset;
                break;
            }
            case OP_JUMP_IF_FALSE: {
                uint16_t offset = READ_SHORT();
                if (isFalsey(peek(0))) vm.ip += offset;
                break;
            }
            case OP_LOOP: {
                uint16_t offset = READ_SHORT();
                vm.ip -= offset;
                break;
            }
            case OP_RETURN: {
                return INTERPRET_OK;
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
}

void freeVM() {
    freeTable(&vm.globalNames);
    freeValueArray(&vm.globalVals);
    freeTable(&vm.strings);
    freeObjects();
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
    Chunk chunk;
    initChunk(&chunk);

    const rlim_t stackSize = INT32_MAX;
    struct rlimit rl;
    int stackResult = getrlimit(RLIMIT_STACK, &rl);
    if (stackResult != 0) {
        runtimeError("Could not give enough stack space for VM.");
        return INTERPRET_RUNTIME_ERROR;
    }
    rl.rlim_cur = stackSize;
    setrlimit(RLIMIT_STACK, &rl);

    if(!compile(source, &chunk)) {
        freeChunk(&chunk);
        return INTERPRET_COMPILE_ERROR;
    }

    vm.chunk = &chunk;
    vm.ip = vm.chunk->code;

    InterpretResult result = run();

    freeChunk(&chunk);
    return result;
}