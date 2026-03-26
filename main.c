#include <debug.h>
#include <vm.h>

int main(void) {
    initVM();

    Chunk chunk;
    initChunk(&chunk);

    writeConstant(&chunk, 1.2, 3);
    writeConstant(&chunk, 3.4, 3);
    writeChunk(&chunk, OP_ADD, 3);
    writeConstant(&chunk, 5.6, 3);
    writeChunk(&chunk, OP_DIVIDE, 3);
    writeChunk(&chunk, OP_NEGATE, 3);
    writeChunk(&chunk, OP_RETURN, 3);

//    disassembleChunk(&chunk, "test chunk");

    interpret(&chunk);
    freeVM();
    freeChunk(&chunk);
    return 0;
}
