//
// Created by stefan on 3/20/26.
//

#include "chunk.h"
#include "memory.h"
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
    writeValueArray(&chunk->constants, value);
    return chunk->constants.size - 1;
}

void writeConstant(Chunk* chunk, Value value, int line) {
    int constant = addConstant(chunk, value);
    if (constant < 256) {
        writeChunk(chunk, OP_CONSTANT, line);
        writeChunk(chunk, (uint8_t)constant, line);
        return;
    }
    writeChunk(chunk, OP_LONG_CONSTANT, line);
    //we encode it little endian
    writeChunk(chunk, (uint8_t)(constant & 0xFF), line);
    writeChunk(chunk, (uint8_t)(constant >> 8 & 0xFF), line);
    writeChunk(chunk, (uint8_t)(constant >> 16 & 0xFF), line);
}

int getLine(Chunk const* chunk, int instructionIdx) {
    ChunkLine const* lineInfo = &chunk->lineInfo;
    int st = -1;
    int dr = lineInfo->size;
    while (dr - st > 1) {
        int mij = (st + dr) / 2;
        if (lineInfo->lines[mij].offset <= instructionIdx) {
            st = mij;
        } else {
            dr = mij;
        }
    }
    return lineInfo->lines[st].line;
}