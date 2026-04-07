//
// Created by stefan on 3/26/26.
//

#include "compiler.h"
#include "debug.h"
#include "memory.h"
#include "vm.h"

#include <stdio.h>
#include <stdarg.h>
#include <string.h>

VM vm;

static void resetStack() {
    vm.stackTop = vm.stack;
}

static bool isFalsey(Value value) {
    return IS_NIL(value) || (IS_BOOL(value) && !AS_BOOL(value));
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
        ObjString* lhsStr = AS_STRING(lhs);
        ObjString* rhsStr = AS_STRING(rhs);

        int length = lhsStr->length + rhsStr->length;

        ObjString* result = makeString(length);
        memcpy(result->data.ownChars, AS_CSTRING(lhs), lhsStr->length);
        memcpy(result->data.ownChars + lhsStr->length, AS_CSTRING(rhs), rhsStr->length);
        result->data.ownChars[length] = '\0';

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

static InterpretResult run() {
    resetStack();
#define READ_BYTE() (*vm.ip++)
#define READ_CONSTANT() (vm.chunk->constants.values[READ_BYTE()])
#define READ_LONG_CONSTANT() (vm.chunk->constants.values[READ_BYTE() | (READ_BYTE() << 8) | (READ_BYTE() << 16)])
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
            case OP_RETURN: {
                printValue(pop());
                printf("\n");
                return INTERPRET_OK;
            }
            default: return INTERPRET_COMPILE_ERROR;
        }
    }
#undef READ_BYTE
#undef READ_CONSTANT
#undef READ_LONG_CONSTANT
#undef BINARY_OP
#undef RETURN_IF_ERR
}

void initVM() {
    resetStack();
    vm.objects = nullptr;
}

void freeVM() {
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