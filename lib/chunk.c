//
// Created by stefan on 3/20/26.
//

#include "chunk.h"
#include "memory.h"
#include "vm.h"
#include <assert.h>

void initChunkLine(ChunkLine* chunkLine) {
    chunkLine->size = 0;
    chunkLine->capacity = 0;
    chunkLine->lines = nullptr;
}

void writeChunkLine(ChunkLine* chunkLine, int line, int instructionIdx) {
    if (chunkLine->size > 0 && line == chunkLine->lines[chunkLine->size - 1].line) {
        return;
    }

    if (chunkLine->capacity == chunkLine->size) {
        auto oldCapacity = chunkLine->capacity;
        chunkLine->capacity = GROW_CAPACITY(oldCapacity);
        chunkLine->lines = GROW_ARRAY(LineInfo, chunkLine->lines, oldCapacity, chunkLine->capacity);
    }

    chunkLine->lines[chunkLine->size].line = line;
    chunkLine->lines[chunkLine->size].offset = instructionIdx;
    ++chunkLine->size;
}
void freeChunkLine(ChunkLine* chunkLine) {
    FREE_ARRAY(LineInfo, chunkLine->lines, chunkLine->capacity);
    initChunkLine(chunkLine);
}

void initChunk(Chunk* chunk) {
    chunk->size = 0;
    chunk->capacity = 0;
    chunk->code = nullptr;
    initValueArray(&chunk->constants);
    initChunkLine(&chunk->lineInfo);
}

void writeChunk(Chunk* chunk, uint8_t byte, int line) {
    if (chunk->capacity == chunk->size) {
        auto oldCapacity = chunk->capacity;
        chunk->capacity = GROW_CAPACITY(oldCapacity);
        chunk->code = GROW_ARRAY(uint8_t, chunk->code, oldCapacity, chunk->capacity);
    }

    chunk->code[chunk->size] = byte;
    writeChunkLine(&chunk->lineInfo, line, chunk->size);
    ++chunk->size;
}

void freeChunk(Chunk* chunk) {
    FREE_ARRAY(uint8_t, chunk->code, chunk->capacity);
    freeValueArray(&chunk->constants);
    freeChunkLine(&chunk->lineInfo);
    initChunk(chunk);
}

int addConstant(Chunk* chunk, Value value) {
    push(value);
    writeValueArray(&chunk->constants, value);
    pop();
    return chunk->constants.size - 1;
}

int getLine(Chunk const* chunk, int instructionIdx) {
    ChunkLine const* lineInfo = &chunk->lineInfo;
    int st = 0;
    int dr = lineInfo->size - 1;
    while (dr >= st) {
        int mij = (st + dr) / 2;
        if (lineInfo->lines[mij].offset == instructionIdx) {
            return lineInfo->lines[mij].line;
        }
        if (lineInfo->lines[mij].offset < instructionIdx) {
            st = mij + 1;
        } else {
            dr = mij - 1;
        }
    }
    return -1;
}