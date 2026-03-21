#include <chunk.h>
#include <debug.h>

int main(void) {
    Chunk chunk;
    initChunk(&chunk);

    for (int idx = 0; idx <= 256; ++idx) {
        writeConstant(&chunk, idx * 2, 123 + idx);
    }

    disassembleChunk(&chunk, "test chunk");
    freeChunk(&chunk);
    return 0;
}
