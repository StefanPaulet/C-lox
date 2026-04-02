//
// Created by stefan on 3/26/26.
//

#include "compiler.h"
#include "debug.h"
#include "vm.h"

#include <stdio.h>

VM vm;

static void resetStack() {
    vm.stackTop = vm.stack;
}

static void ternary() {
    Value ifFalse = pop();
    Value ifTrue = pop();
    Value condition = pop();
    if (condition) {
        push(ifTrue);
    } else {
        push(ifFalse);
    }
}

static InterpretResult run() {
    resetStack();
#define READ_BYTE() (*vm.ip++)
#define READ_CONSTANT() (vm.chunk->constants.values[READ_BYTE()])
#define READ_LONG_CONSTANT() (vm.chunk->constants.values[READ_BYTE() | (READ_BYTE() << 8) | (READ_BYTE() << 16)])
#define BINARY_OP(op) \
    do { \
        Value rhs = pop(); \
        Value lhs = pop(); \
        push(lhs op rhs); \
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
            case OP_RETURN: {
                printValue(pop());
                printf("\n");
                return INTERPRET_OK;
            }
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
            case OP_NEGATE: push(-pop()); break;
            case OP_ADD: BINARY_OP(+); break;
            case OP_SUBTRACT: BINARY_OP(-); break;
            case OP_MULTIPLY: BINARY_OP(*); break;
            case OP_DIVIDE: BINARY_OP(/); break;
            case OP_TERNARY: ternary(); break;
            default: {
                return INTERPRET_COMPILE_ERROR;
            }
        }
    }
#undef READ_BYTE
#undef READ_CONSTANT
#undef READ_LONG_CONSTANT
#undef BINARY_OP
}

void initVM() {

}

void freeVM() {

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