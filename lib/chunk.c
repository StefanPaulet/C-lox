//
// Created by stefan on 3/20/26.
//

#include "chunk.h"
#include "memory.h"

void initChunk(Chunk* chunk) {
    chunk->size = 0;
    chunk->capacity = 0;
    chunk->code = nullptr;
    initValueArray(&chunk->constants);
    chunk->lines = nullptr;
}

void writeChunk(Chunk* chunk, uint8_t byte, int line) {
    if (chunk->capacity == chunk->size) {
        auto oldCapacity = chunk->capacity;
        chunk->capacity = GROW_CAPACITY(oldCapacity);
        chunk->code = GROW_ARRAY(uint8_t, chunk->code, oldCapacity, chunk->capacity);
        chunk->lines = GROW_ARRAY(int, chunk->lines, oldCapacity, chunk->capacity);
    }

    chunk->code[chunk->size] = byte;
    chunk->lines[chunk->size] = line;
    ++chunk->size;
}

void freeChunk(Chunk* chunk) {
    FREE_ARRAY(uint8_t, chunk->code, chunk->capacity);
    freeValueArray(&chunk->constants);
    FREE_ARRAY(int, chunk->lines, chunk->capacity);
    initChunk(chunk);
}

int addConstant(Chunk* chunk, Value value) {
    writeValueArray(&chunk->constants, value);
    return chunk->constants.size - 1;
}